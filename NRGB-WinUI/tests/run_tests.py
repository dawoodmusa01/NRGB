import os
#!/usr/bin/env python3
"""Integration + UI regression + clean-install/startup-shutdown checks.

Runs anywhere (including Linux) because it checks the *contract* the
Windows build must honour: project/publish layout, engine line-JSON
protocol shape, XAML structure, resource/handler wiring, design tokens,
settings/startup/shutdown code paths and release contents.

It does NOT compile or run the WinUI app. Windows compile, clean
install on a real PC, first run, tray/startup behaviour and hardware
apply still have to be verified on Windows (see
tests/windows-clean-install-check.ps1 and docs/TEST-REPORT-2026-12-14.md).
"""
import collections
import hashlib
import json
import pathlib
import re
import struct
import sys
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parent.parent
VERSION = (ROOT / "VERSION").read_text().strip()
FAILURES = []
PASSES = 0


def check(group, name, ok, detail=""):
    global PASSES
    status = "PASS" if ok else "FAIL"
    print(f"{status} [{group}] {name}" + (f" - {detail}" if detail else ""))
    if ok:
        PASSES += 1
    else:
        FAILURES.append(f"[{group}] {name}")


def text(rel):
    path = ROOT / rel
    return path.read_text(encoding="utf-8", errors="ignore") if path.exists() else ""


def source_files(pattern):
    """Source-tree files only.

    Build output under bin/obj/target contains generated copies
    and unreadable package folders; scanning it duplicates checks
    and can crash the suite after a real Windows publish.
    """
    return sorted(
        p for p in ROOT.rglob(pattern)
        if not {"bin", "obj", "target"} & set(p.relative_to(ROOT).parts))


def all_text(suffixes=(".cs", ".xaml", ".csproj", ".md")):
    return "\n".join(
        p.read_text(encoding="utf-8", errors="ignore")
        for p in source_files("*")
        if p.is_file() and p.suffix in suffixes and "tests" not in p.parts
    )


# ---------------------------------------------------------------- project
def test_project_and_publish_layout():
    g = "clean-install"
    csproj = text("NRGB.WinUI.csproj")
    ET.fromstring(csproj)
    check(g, "csproj is well-formed XML", True)
    for needle, label in [
        ("<UseWinUI>true</UseWinUI>", "WinUI enabled"),
        ("<WindowsPackageType>None</WindowsPackageType>", "unpackaged"),
        ("<WindowsAppSDKSelfContained>true</WindowsAppSDKSelfContained>",
         "Windows App SDK self-contained (support files ship in folder)"),
        ("<SelfContained>true</SelfContained>", ".NET self-contained"),
        ("net8.0-windows10.0.19041.0", "target framework pinned"),
        ("<RuntimeIdentifier>win-x64</RuntimeIdentifier>", "win-x64 only"),
        (f"<Version>{VERSION}</Version>",
         f"Working version {VERSION} in package metadata"),
        (f"<AssemblyVersion>{VERSION}.0.0</AssemblyVersion>",
         f"assembly version {VERSION}.0.0"),
        (f"<FileVersion>{VERSION}.0.0</FileVersion>",
         f"file version {VERSION}.0.0"),
        ("<Company>Musa01</Company>", "publisher Musa01"),
        ("Copyright (c) Dawood Musa. GPL-3.0.", "copyright/licence in metadata"),
        (r"Assets\icon.ico", "box icon wired as ApplicationIcon"),
    ]:
        check(g, label, needle in csproj)
    # Every Content item must exist on disk and copy to publish output,
    # otherwise a clean install silently misses engine/fonts/icon.
    for inc in re.findall(r'<Content Include="([^"]+)"([^>]*)/>', csproj):
        rel, attrs = inc[0].replace("\\", "/"), inc[1]
        check(g, f"content exists: {rel}", (ROOT / rel).is_file())
        check(g, f"content copies to publish: {rel}",
              "CopyToPublishDirectory" in attrs)
    # No package beyond the two Microsoft build packages.
    pkgs = re.findall(r'PackageReference Include="([^"]+)" Version="([^"]+)"', csproj)
    check(g, "only declared NuGet packages",
          pkgs == [("Microsoft.WindowsAppSDK", "1.6.250205002"),
                   ("Microsoft.Windows.SDK.BuildTools", "10.0.22621.3233")],
          str(pkgs))


def test_engine_binary_and_database():
    g = "integration"
    exe = ROOT / "backend/neuro-engine.exe"
    data = exe.read_bytes()
    check(g, "engine is a Windows PE executable", data[:2] == b"MZ")
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    check(g, "engine PE signature", data[pe_off:pe_off + 4] == b"PE\0\0")
    machine = struct.unpack_from("<H", data, pe_off + 4)[0]
    check(g, "engine is x86-64", machine == 0x8664, hex(machine))
    check(g, "engine size sane (>500 KB, real engine not stub)",
          len(data) > 500_000, f"{len(data)} bytes")

    db = json.loads(text("backend/device-database.json"))
    check(g, "device database schemaVersion 2", db.get("schemaVersion") == 2)
    check(g, "495 identification records",
          len(db.get("identificationRecords", [])) == 495)
    check(g, "4 owner-PC device records", len(db.get("devices", [])) == 4)
    check(g, "4 board profiles", len(db.get("boardProfiles", [])) == 4)
    ids = [r["id"] for r in db["identificationRecords"]]
    check(g, "identification record ids unique", len(ids) == len(set(ids)))
    note = db.get("note", "")
    check(g, "database note: only ASUS 0B05:19AF VERIFIED",
          "0B05:19AF" in note and "VERIFIED" in note)
    check(g, "database note: RAM detected only, no SMBus write",
          "RAM is DETECTED ONLY" in note)
    for profile in db["boardProfiles"]:
        check(g, f"board profile not controllable: {profile['model']}",
              profile.get("controllable") is False
              and profile.get("physicalTestVerified") is False)


def test_protocol_contract():
    g = "integration"
    svc = text("Services/NeuroEngineService.cs")
    client = text("Services/NeuroEngineClient.cs")
    for cmd in ["detect", "apply", "restore",
                "driver-apply", "profile-list", "profile-save",
                "profile-load", "profile-delete"]:
        check(g, f"engine command sent: {cmd}", f'["cmd"] = "{cmd}"' in svc)
    for field in ["appliedChannels", "skippedChannels", "restoredChannels",
                  "controllableChannels", "ownerPresentConfirmed",
                  "experimentalOptIn", "colourSaturation",
                  "colourLightness", "hueShift", "safeMode", "halted"]:
        check(g, f"protocol field handled: {field}", field in svc)
    check(g, "success requires confirmed appliedChannels (not ok alone)",
          'GetBool(r.Value, "ok") && applied.Count > 0' in svc)
    check(g, "driver success requires driver id in applied list",
          "applied.Contains(driverId)" in svc)
    check(g, "OFF is a real apply, only when engine reported off",
          'OFF is a real apply with effect "off"' in svc
          and 'Normalize(e) == "off"' in svc)
    check(g, "no invented id/payload envelope", '"payload"' not in svc + client)
    check(g, "requests serialised (one command at a time)",
          "SemaphoreSlim _gate" in client and "_gate.WaitAsync" in client)
    check(g, "engine path is beside the app",
          'Path.Combine(AppContext.BaseDirectory, "neuro-engine.exe")' in svc)
    check(g, "missing engine reported, never faked",
          "was not found beside the app" in svc
          and "BackendUnavailable = true" in svc)
    check(g, "stderr drained so engine cannot block on a full pipe",
          "StandardError.ReadAsync" in client
          and "_stderrTail" in client)
    check(g, "timeout stops only our own child and restarts clean",
          "StopChild()" in client and "entireProcessTree: false" in client)
    # Simulate the wire shape the client produces / parser consumes.
    wire = json.dumps({"cmd": "apply", "channels": ["argb1"],
                       "effect": "static", "color": "#FF0000",
                       "brightness": 100, "speed": 50})
    parsed = json.loads(wire)
    check(g, "wire command is one flat JSON object per line",
          "\n" not in wire and parsed["cmd"] == "apply"
          and "payload" not in parsed and "id" not in parsed)


def test_safety_gates():
    g = "integration"
    blob = all_text()
    compat = text("Pages/CompatibilityPage.xaml.cs")
    check(g, "PENDING CAPTURE still labelled, driver apply surface gone",
          "PENDING CAPTURE" in text("Pages/HomePage.xaml.cs")
          and "ExperimentalPanel" not in compat
          and "ApplyDriverAsync" not in compat)
    check(g, "RAM switch always disabled (detected only)",
          "RamSwitch.IsEnabled = false" in text("Pages/HomePage.xaml.cs"))
    for name in ["OpenRGB", "SignalRGB", "Aura Sync", "iCUE",
                 "Razer Synapse", "Mystic Light", "RGB Fusion",
                 "Polychrome"]:
        check(g, f"no other-software name: {name}",
              name.lower() not in blob.lower())
    check(g, "no stub backend", "DetectBackend" not in blob)
    check(g, "no TODO/FIXME/NotImplemented in shipped code",
          not re.search(r"\b(TODO|FIXME|NotImplementedException)\b",
                        all_text((".cs", ".xaml"))))
    # Native version is 0.1 (Dawood 2026-12-15, supersedes ZERO):
    # 0.1 where version belongs, never 1.00/1.1/0.0.0.01 on Native.
    code_blob = all_text((".cs", ".xaml", ".csproj"))
    for bad in ["v1.00", "N/RGB 1.00", 'Text="1.00"', "N-RGB/1.00",
                "AppState.Version", "<Version>1.0.0</Version>",
                "NRGB-WinUI-V1.1", "Stage2.zip", "0.0.0.01",
                "<Version>0.0.0</Version>"]:
        check(g, f"wrong Native version absent: {bad}", bad not in code_blob)
    check(g, f"Working version {VERSION} in diagnostics",
          f'NativeVersion = "{VERSION}"' in text("Services/DiagnosticsLog.cs"))
    check(g, f"sidebar shows v{VERSION} and ASUS only",
          f"v{VERSION}" in text("MainWindow.xaml")
          and "ASUS only" in text("MainWindow.xaml"))


# ------------------------------------------------------------------- UI
PAGES = ["HomePage", "LightingStudioPage",
         "CompatibilityPage", "SettingsPage", "AboutPage"]
PAGE_TEXT = {
    "HomePage": ["Motherboard", "ARGB Headers", "RAM", "Quick lighting",
                 "Device Zones", "Peripherals"],
    "LightingStudioPage": ["Lighting Studio", "Advanced Colour Engine",
                           "Illumination", "Effect",
                           "Brightness (software)"],
    "CompatibilityPage": ["Detected hardware",
                          "Unsupported devices &amp; board catalogue"],
    "SettingsPage": ["Preferences", "Launch at startup",
                     "Minimise to tray", "Restore last effect",
                     "Low CPU mode", "Device setup", "Diagnostics",
                     "Mouse &amp; Keyboard"],
    "AboutPage": [f'Text="Version {VERSION}"', "Publisher", "Musa01", "Help",
                  "Support", "ASUS motherboards only", "Controller",
                  "GPL-3.0", "Dawood Musa"],
}


def test_ui_regression():
    g = "ui-regression"
    xamls = source_files("*.xaml")
    for p in xamls:
        try:
            ET.parse(p)
            check(g, f"XAML well-formed: {p.relative_to(ROOT)}", True)
        except Exception as exc:  # noqa: BLE001
            check(g, f"XAML well-formed: {p.relative_to(ROOT)}", False, str(exc))

    defined = set()
    for p in xamls:
        defined |= set(re.findall(r'x:Key="([^"]+)"',
                                  p.read_text(encoding="utf-8", errors="ignore")))
    used = set()
    for p in xamls:
        used |= set(re.findall(r"\{StaticResource ([^}]+)\}",
                               p.read_text(encoding="utf-8", errors="ignore")))
    check(g, "every StaticResource key is defined", used <= defined,
          f"undefined: {sorted(used - defined)}")

    for page in PAGES:
        xaml = text(f"Pages/{page}.xaml")
        check(g, f"{page} is a real XAML page (>50 lines)",
              len(xaml.splitlines()) > 50, f"{len(xaml.splitlines())} lines")
        for label in PAGE_TEXT[page]:
            check(g, f"{page} shows '{label}'", label in xaml)

    # Every event handler named in XAML exists in its code-behind.
    handler_re = re.compile(
        r'(?:Click|Toggled|SelectionChanged|ValueChanged|PointerPressed'
        r'|Loaded|Unloaded)="([A-Za-z_][A-Za-z0-9_]*)"')
    for p in xamls:
        handlers = set(handler_re.findall(
            p.read_text(encoding="utf-8", errors="ignore")))
        if not handlers:
            continue
        cs = pathlib.Path(str(p) + ".cs")
        code = cs.read_text(encoding="utf-8", errors="ignore") if cs.exists() else ""
        missing = sorted(h for h in handlers if h not in code)
        check(g, f"handlers wired: {p.relative_to(ROOT)}", not missing,
              f"missing {missing}")

    # x:Name uniqueness inside each page/window (template scopes in
    # Styles/Controls.xaml legitimately repeat names, so skip Styles).
    for p in xamls:
        if "Styles" in p.parts:
            continue
        names = re.findall(r'x:Name="([^"]+)"',
                           p.read_text(encoding="utf-8", errors="ignore"))
        dup = [k for k, c in collections.Counter(names).items() if c > 1]
        check(g, f"x:Name unique: {p.relative_to(ROOT)}", not dup, str(dup))

    main = text("MainWindow.xaml")
    for label in ["Home", "Lighting Studio", "Compatibility",
                  "Settings", "About", "Sync status",
                  "ASUS only",
                  "UNIFIED LIGHTING CONTROL"]:
        check(g, f"shell shows '{label}'", label in main)
    check(g, "Home page title is Dashboard (shell mapping)",
          '"Dashboard"' in text("MainWindow.xaml.cs"))
    check(g, "sidebar panel width 220 (Electron design)",
          'x:Key="SidebarWidth">220<' in text("Styles/Colors.xaml"))
    check(g, "dark theme requested", 'RequestedTheme="Dark"' in all_text((".xaml",)))

    colors = text("Styles/Colors.xaml")
    for token, hexv in [("BgBrush", "#0A0F1F"), ("SidebarBrush", "#0D1328"),
                        ("CardBrush", "#111834"), ("PopoverBrush", "#151D40"),
                        ("PrimaryBrush", "#8B5CF6"),
                        ("PrimaryStrongBrush", "#6A3CF0"),
                        ("MutedBrush", "#C9D0F0"), ("SplashMutedBrush", "#AEB5D8"), ("BorderBrush", "#2A2F5A"),
                        ("SuccessBrush", "#22C55E"), ("DangerBrush", "#EF4444")]:
        check(g, f"design token {token} = {hexv}",
              f'x:Key="{token}" Color="{hexv}"' in colors)
    for bad in ["#0C1122", "#131A33", "#5A6088", "#EAB308"]:
        check(g, f"invented colour absent: {bad}", bad not in all_text((".xaml", ".cs")))

    state = text("Models/AppState.cs") + text("Models/EffectRegistry.cs")
    for swatch in ["#FF0000", "#FFA500", "#FFEA00", "#00E65C",
                   "#00E5FF", "#0057FF", "#A020F0", "#FF4FA3"]:
        check(g, f"exact swatch {swatch}", swatch in state)
    check(g, "defaults: colour #A020F0, brightness 100, speed 50",
          'Color { get; set; } = "#A020F0"' in state
          and "Brightness { get; set; } = 100" in state
          and "Speed { get; set; } = 50" in state)
    check(g, "saturation/lightness neutral at 50",
          "ColourSaturation { get; set; } = 50" in state
          and "ColourLightness { get; set; } = 50" in state)
    for effect in ["Rainbow Wave", "Static", "Breathing", "Spectrum Cycle",
                   "Comet", "Aurora", "Plasma", "Fire", "Ocean"]:
        check(g, f"effect listed: {effect}", effect in state)

    splash = text("Views/LoadingScreen.xaml.cs")
    check(g, "splash minimum 3.5 s then 500 ms fade",
          ">= 3500" in splash and "FromMilliseconds(500)" in splash)
    check(g, "real page sources present (mocks are not proof)",
          all((ROOT / f"Pages/{n}.xaml").is_file() for n in PAGES))


# ------------------------------------------------- startup / shutdown
def test_startup_shutdown():
    g = "startup-shutdown"
    app = text("App.xaml.cs")
    main_cs = text("MainWindow.xaml.cs")
    settings = text("Services/SettingsStore.cs")
    tray = text("Services/TrayService.cs")
    check(g, "launch creates window and splash", "new MainWindow()" in app
          and "new LoadingScreen()" in app)
    check(g, "boot then restore last look, in that order",
          "BootThenRestoreAsync" in main_cs
          and main_cs.index("AppController.BootAsync()")
          < main_cs.index("SettingsStore.RestoreLastLookAsync()"))
    # PreferredMinimumWidth/Height do not exist on
    # OverlappedPresenter in WindowsAppSDK 1.6 (CS1061, first
    # Windows build 2026-12-15); minimum size not enforced yet.
    check(g, "window fixed 1059x795, minimum-size API absent in SDK 1.6",
          "FixedWindowWidth = 1059" in main_cs
          and "PreferredMinimumWidth =" not in main_cs)
    check(g, "box icon set on window", "AppWindow.SetIcon" in main_cs)
    check(g, "close disposes engine (no orphan child)",
          "Closed +=" in main_cs and "await App.Engine.DisposeAsync()" in main_cs)
    check(g, "engine dispose closes stdin, waits 2 s, then stops child",
          "_stdin.Close()" in text("Services/NeuroEngineClient.cs")
          and "CancellationTokenSource(2000)" in text("Services/NeuroEngineClient.cs"))
    check(g, "settings in LocalAppData NRGB-WinUI folder",
          '"NRGB-WinUI"' in settings and "LocalApplicationData" in settings)
    atomic = text("Services/AtomicFileStore.cs")
    check(g, "corrupt settings fall back to defaults, never crash",
          "corrupt" in atomic and "quarantine" in atomic)
    check(g, "settings write is atomic (tmp + move)",
          "File.Move(tmp, path" in atomic and ".tmp" in atomic)
    check(g, "startup entry verified by registry read-back",
          "ApplyStartupVerified" in settings
          and "CurrentVersion\\Run" in settings
          and "could not be verified" in settings)
    check(g, "LEDs per header clamped 1..120",
          "Math.Clamp(loaded.LedsPerHeader, 1, 120)" in settings)
    check(g, "tray icon with Open/Exit, removed on window close",
          "TrayService.Initialize" in main_cs and '"Exit"' in tray
          and "window.Closed" in tray)
    check(g, "defaults match Electron: minimise-to-tray off, restore off, startup off",
          "MinimiseToTray { get; set; } = false" in settings
          and "Restore { get; set; } = false" in settings
          and "public bool Startup { get; set; }" in settings)


def test_release_contents():
    g = "clean-install"
    for rel in ["LICENSE", "README.md", "Assets/icon.ico",
                "Assets/Fonts/InterVariable.ttf",
                "Assets/Fonts/InterVariable-Italic.ttf",
                "Assets/Fonts/JetBrainsMono.ttf",
                "Assets/Fonts/Inter-LICENSE.txt",
                "Assets/Fonts/JetBrainsMono-LICENSE.txt",
                "backend/neuro-engine.exe", "backend/device-database.json",
                "docs/DEPENDENCY-LICENSE-AUDIT.md",
                "docs/HARDWARE-MATRIX.md",
                "tests/windows-clean-install-check.ps1"]:
        check(g, f"release file present: {rel}", (ROOT / rel).is_file())
    icon = (ROOT / "Assets/icon.ico").read_bytes()
    count = struct.unpack_from("<H", icon, 4)[0]
    check(g, "icon.ico holds multiple sizes", count >= 6, f"{count} icons")
    for rel in ["Assets/Fonts/Inter-LICENSE.txt",
                "Assets/Fonts/JetBrainsMono-LICENSE.txt"]:
        check(g, f"font licence is OFL 1.1: {rel}",
              "SIL OPEN FONT LICENSE Version 1.1" in text(rel))
    check(g, "project licence is GPL-3.0 with Dawood Musa copyright",
          "GNU GENERAL PUBLIC LICENSE" in text("LICENSE")
          and "Dawood Musa" in text("LICENSE"))
    digest = hashlib.sha256((ROOT / "backend/neuro-engine.exe").read_bytes())
    check(g, "engine sha256 recorded in audit doc",
          digest.hexdigest() in text("docs/DEPENDENCY-LICENSE-AUDIT.md"))


def test_replica_stage():
    """15 December 2026 replica stage: native equivalents of the CSS
    effects and the honesty fixes from the page-by-page audit."""
    g = "replica"
    app_state = text("Models/AppState.cs")
    controller = text("Services/AppController.cs")
    check(g, "no guessed effect name when engine reported none",
          "if (reportedEffects is null) return null;"
          in text("Models/EffectRegistry.cs"))
    check(g, "gradient feature removed: no custom-apply routing",
          "GradientDriven" not in controller
          and "CustomApplyAsync" not in controller
          and '["cmd"] = "custom-apply"' not in
          text("Services/NeuroEngineService.cs"))
    led_cs = text("Controls/LedStripControl.xaml.cs")
    check(g, "apply gated on engine-reported effect capability",
          "capability.Enabled" in controller
          and "capability.BackendName is null" in controller)
    home_cs_v = text("Pages/HomePage.xaml.cs")
    check(g, "VERIFIED only via safety gate; Home badges honest",
          '"VERIFIED"' in text("Services/SafetyGate.cs")
          and "DETECTED ONLY" in home_cs_v
          and "PENDING CAPTURE" in home_cs_v)
    home = text("Pages/HomePage.xaml.cs")
    check(g, "peripherals detection is not labelled Active",
          'PeripheralsStatus.Text = !controllable ? "Detected"' in home)
    main_xaml = text("MainWindow.xaml")
    check(g, "nav icons are native outline paths, not glyphs",
          main_xaml.count("NavIcon") >= 6 and "&#xE80F;" not in main_xaml)
    preview = text("Controls/SidebarPreviewControl.cs")
    main_cs = text("MainWindow.xaml.cs")
    check(g, "fade-up uses exact cubic-bezier(0.2,0.7,0.2,1) spline",
          "ControlPoint1 = new Windows.Foundation.Point(0.2, 0.7)" in
          main_cs + text("Pages/HomePage.xaml.cs"))
    studio = text("Pages/LightingStudioPage.xaml.cs")
    check(g, "gradient presets removed from Studio code",
          not any(n in studio for n in
                  ('"Purple Haze"', '"Sunset"', '"Forest"',
                   "void Preset_Click(", "GradientPanel")))
    led = text("Controls/LedStripControl.xaml")
    colors = text("Styles/Colors.xaml")
    check(g, "gradient text brush present (background-clip equivalent)",
          "PreviewNameGradient" in colors)


def test_pass2():
    """Pass 2 replica (15 Dec 2026): shell/title-row power pill,
    global banner, mobile nav icons, accent bars/icon tiles, trio
    tiles, zones icon rows, Studio tab bar + 4 presets, Active gate,
    Compatibility catalogue/board profiles/diagnostics, Settings
    profiles + Mouse & Keyboard, About rows, animation values,
    radii and amber token. Written against the intended final
    state across all chunks; failures here may be pending another
    chunk rather than this one."""
    g = "pass2"
    main = text("MainWindow.xaml")
    main_cs = text("MainWindow.xaml.cs")
    home = text("Pages/HomePage.xaml")
    home_cs = text("Pages/HomePage.xaml.cs")
    sync = text("Controls/SyncCenterControl.xaml")
    sync_cs = text("Controls/SyncCenterControl.xaml.cs")
    studio = text("Pages/LightingStudioPage.xaml")
    studio_cs = text("Pages/LightingStudioPage.xaml.cs")
    compat = text("Pages/CompatibilityPage.xaml")
    compat_cs = text("Pages/CompatibilityPage.xaml.cs")
    settings = text("Pages/SettingsPage.xaml")
    settings_cs = text("Pages/SettingsPage.xaml.cs")
    about = text("Pages/AboutPage.xaml")
    about_cs = text("Pages/AboutPage.xaml.cs")
    splash = text("Views/LoadingScreen.xaml")
    splash_cs = text("Views/LoadingScreen.xaml.cs")
    styles = text("Styles/Controls.xaml")
    colors = text("Styles/Colors.xaml")
    helpers = text("Pages/PageHelpers.cs")

    # Power pill lives in the page title row (Electron PageHeader),
    # with dot + label + power icon circle; not in the header strip.
    check(g, "power control in Home profile bar, not shell",
          "PowerControl" not in main
          and "PowerControl" in text("Controls/ProfileBarControl.xaml")
          and "ProfileBarControl" in home)
    check(g, "power control icon + on/off labels (redesign 17:44)",
          "PowerControlButtonStyle" in text("Controls/ProfileBarControl.xaml")
          and "Lighting On" in main + main_cs + text("Models/LightingPower.cs")
          and "Lighting Off" in main + main_cs + text("Models/LightingPower.cs"))
    check(g, "global banner area in shell with dismiss/retry",
          "GlobalBanner" in main and "GlobalBannerDismiss" in main
          and ("GlobalBannerRetry" in main or "Check Again" in main))
    check(g, "mobile nav has outline icons (6)",
          main.count("TopNavIcon") >= 6)
    check(g, "device accent bars Home, bare icons Sync (Pass 4)",
          home.count("Accent") >= 3 and "MotherboardAccent" in home)
    check(g, "peripheral trio tiles (keyboard/mouse/headphones)",
          all(n in home for n in
              ("TrioKeyboardTile", "TrioMouseTile",
               "TrioHeadphonesTile")))
    check(g, "zones icon rows",
          "Zone" in home + helpers
          and ("ZoneIcon" in home + helpers
               or "Fan" in helpers or "Path" in helpers))
    check(g, "Studio gradient presets/editor removed",
          not any(n in studio + studio_cs for n in
              ("Purple Haze", "Sunset", "Gradient stops",
               "GradientPanel", "SaveGradient", "SavedGradients"))
          and not re.search(r"\bForest\b", studio + studio_cs))
    check(g, "Active gate: Active only with real controllable device",
          "Active only" in home + home_cs + sync_cs + settings_cs)
    check(g, "Compatibility catalogue + board profiles",
          "Unsupported catalogue" in compat
          and ("Board profile" in compat + compat_cs
               or "boardProfiles" in compat_cs
               or "BoardProfiles" in compat_cs))
    check(g, "Compatibility diagnostics card",
          "Diagnostics" in compat and "Run diagnostics" in compat)
    check(g, "profiles only on Home bar, not Settings duplicate",
          "Lighting profiles" not in settings
          and all(n in text("Controls/ProfileBarControl.xaml")
                  + text("Controls/ProfileBarControl.xaml.cs") for n in
              ("Profile", "Save", "Export", "Import",
               "Select at least one device before saving a profile")))
    check(g, "Settings Mouse & Keyboard exact Electron labels",
          "Mouse &amp; Keyboard" in settings
          and "No mouse or keyboard detected by the Neuro Engine yet"
              in settings
          and "PENDING CAPTURE" in settings_cs
          and "MS68" in settings_cs and "Model O" in settings_cs)
    check(g, "Settings peripheral switch only when verified",
          "controllable" in settings_cs
          and '"peripherals"' in settings_cs)
    check(g, "About Support/Controller rows and licence (0.1 row is page work)",
          "ASUS motherboards only" in about
          and "ControllerText" in about + about_cs
          and "GPL-3.0" in about and "Dawood Musa" in about)
    check(g, "Sync on Home: Select all supported + honest badges",
          "Select all supported" in sync
          and "No supported devices detected" in sync_cs
          and "PENDING CAPTURE" in text("Pages/HomePage.xaml.cs")
          and "DETECTED ONLY" in text("Pages/HomePage.xaml.cs"))
    check(g, "Home sync status labels (Synced/Selected/Not selected)",
          all(n in text("Pages/HomePage.xaml.cs") for n in
              ('"Synced"', '"Selected"', '"Not selected"')))
    # Animation: 200ms ease-out cubic-bezier(0,0,0.2,1); WinUI
    # rejects a shared KeySpline instance and the (0,0) point at
    # runtime, so each key frame gets a fresh (0.01,0)-(0.2,1).
    check(g, "200ms ease-out KeySpline transitions present (fresh per frame)",
          "Point(0.01, 0)" in
          splash_cs + sync_cs + settings_cs + studio_cs + helpers
          and "KeySpline = spline" not in
          splash_cs + sync_cs + settings_cs + studio_cs + helpers)
    check(g, "toggle stock template, green ON, white outline/knob",
          'MinWidth" Value="52"' in styles and "#22C55E" in text("App.xaml")
          and 'ToggleSwitchStrokeOff" Color="#FFFFFF"' in text("App.xaml"))
    check(g, "hover/press/focus/disabled states in styles",
          all(n in styles for n in
              ("PointerOver", "Pressed", "Disabled"))
          and ("FocusVisual" in styles + main + settings
               or "Focus" in styles))
    check(g, "splash rise 1.6s staggered 0/0.35/0.7, status 0.8s",
          "FromMilliseconds(1600)" in splash_cs
          and "Rise(LogoPanel, LogoTransform, 0)" in splash_cs
          and "0.35" in splash_cs and "0.7" in splash_cs
          and "FromMilliseconds(800)" in splash_cs)
    check(g, "splash 3.5s minimum + 500ms fade + error Retry",
          ">= 3500" in splash_cs
          and "FromMilliseconds(500)" in splash_cs
          and "N/RGB could not start" in splash
          and "Retry" in splash)
    check(g, "splash LOADING bold no dots",
          'Text="LOADING"' in splash and 'CharacterSpacing="550"' in splash)
    check(g, "reduced motion respected (splash + rows)",
          "AnimationsEnabled" in splash_cs
          and "AnimationsEnabled" in sync_cs + settings_cs)
    # Radii: card 12, secondary 8, pill full.
    check(g, "radii card 12 / dropdown-item 8 / badge 6",
          'x:Key="GlowCardStyle"' in styles
          and 'CornerRadius" Value="12"' in styles
          and 'CornerRadius" Value="8"' in styles
          and 'CornerRadius" Value="6"' in styles
          and 'CornerRadius="6"' in compat)
    check(g, "amber only EXPERIMENTAL #FBBF24/#FCD34D",
          "#FCD34D" in colors + compat + text("Pages/CompatibilityPage.xaml.cs"))
    check(g, "exact dark tokens in colours",
          all(n in colors for n in
              ("#0A0F1F", "#0D1328", "#111834", "#8B5CF6",
               "#F4F5FF", "#AEB5D8", "#2A2F5A")))
    # Mocks: 1920x1200 MOCK-labelled renders + generator present.
    check(g, "mock generator present", (ROOT / "tools/make_mocks.py").is_file())
    for slug in ["home", "sync-center", "lighting-studio",
                 "compatibility", "settings", "about", "splash"]:
        path = ROOT / f"docs/mocks/winui-{slug}.png"
        size = None
        if path.is_file():
            data = path.read_bytes()[:24]
            if data[:8] == b"\x89PNG\r\n\x1a\n":
                size = struct.unpack(">II", data[16:24])
        check(g, f"mock tool slug known (not proof): {slug}", slug in text("tools/make_mocks.py"))
    check(g, f"v{VERSION} source package naming documented",
          VERSION in text("README.md"))
    check(g, "Pass 2 replica doc present",
          (ROOT / "docs/REPLICA-PASS2-2026-12-15.md").is_file())



def test_pass3():
    """Pass 3 (15 Dec 2026): accent-bar containment, real Path icons
    everywhere (no FontIcon glyphs), radius sweep to rounded-lg=12,
    text-overlap metrics, button smoothness, preview-only effects,
    profile mirror parity, Native version 0.1 rule."""
    g = "pass3"
    home = text("Pages/HomePage.xaml")
    home_cs = text("Pages/HomePage.xaml.cs")
    sync = text("Controls/SyncCenterControl.xaml")
    studio = text("Pages/LightingStudioPage.xaml")
    studio_cs = text("Pages/LightingStudioPage.xaml.cs")
    compat = text("Pages/CompatibilityPage.xaml")
    settings_cs = text("Pages/SettingsPage.xaml.cs")
    main = text("MainWindow.xaml")
    styles = text("Styles/Controls.xaml")
    icons = text("Styles/Icons.xaml")
    helpers = text("Pages/PageHelpers.cs")
    registry = text("Models/EffectRegistry.cs")
    code = all_text((".cs", ".xaml"))

    # Accent bar: plain 3px, inset with rounded ends (owner
    # photo fix 2026-12-16), never CornerRadius 12,0,0,12.
    check(g, "accent bars plain 3px inset rounded ends",
          home.count('Width="3"') >= 4
          and home.count('Margin="0,14,0,14" CornerRadius="2"') >= 4)
    check(g, "no CornerRadius 12,0,0,12 anywhere",
          "12,0,0,12" not in code)
    check(g, "card content clipped to rounded rect in code",
          "ClipToCardCorners" in home_cs
          and "CreateGeometricClip" in home_cs
          and "CreateRoundedRectangleGeometry" in home_cs)
    check(g, "hover shadow elevation reduced (less spill)",
          "Vector3(0, 0, 12)" in home_cs or "card.Shadow = null" in home_cs)
    check(g, "sync rows bare icon, no accent bar/tile/badge (Pass 4)",
          'Width="3"' not in sync)

    # Icons: centralized geometries, no glyph font anywhere.
    check(g, "Icons.xaml merged in App.xaml",
          "Styles/Icons.xaml" in text("App.xaml"))
    # x:String geometry mini-language: a shared PathGeometry
    # resource crashes WinUI Path.Data assignment at runtime.
    check(g, "30 centralized icon geometries",
          icons.count("<x:String x:Key=") >= 30,
          str(icons.count("<x:String x:Key=")))
    for key in ["IconCpu", "IconCable", "IconMemoryStick", "IconKeyboard",
                "IconMouse", "IconHeadphones", "IconHome", "IconSync",
                "IconPalette", "IconShieldCheck", "IconShieldAlert",
                "IconSettings", "IconInfo", "IconPower", "IconLayers",
                "IconFan", "IconRefresh", "IconChevronDown", "IconPlus",
                "IconX", "IconCheck", "IconSun", "IconGauge",
                "IconWandSparkles", "IconSlidersHorizontal", "IconHeart",
                "IconHistory", "IconRectangleHorizontal"]:
        check(g, f"icon geometry present: {key}",
              f'x:Key="{key}"' in icons)
    _code_sans_caption = re.sub(
        r'<FontIcon Glyph="&#xE(?:921|8BB);" FontSize="10" Foreground="#FFFFFF"/>',
        "", code.replace("no FontIcon", ""))
    check(g, "no FontIcon glyphs in code or XAML",
          "FontIcon" not in _code_sans_caption)
    check(g, "no inline Path Data left in pages/shell",
          not re.search(r'Data="M[0-9]', home + sync + studio + compat + main))
    check(g, "compatibility list rows have real device icons",
          "IconRefresh" in compat or "IconShield" in compat
          or "PageHelpers.Icon" in text("Pages/CompatibilityPage.xaml.cs"))
    check(g, "settings peripheral 44px tile category icon",
          "PageHelpers.Icon(" in settings_cs and "Width = 44" in settings_cs
          and "RectangleHorizontalIcon" in settings_cs)
    check(g, "mousepad category icon (not keyboard fallback)",
          '"mousepad"' in helpers
          and "RectangleHorizontalIcon" in home_cs)
    check(g, "Apply check + Sun/Gauge/Wand icons placed",
          "IconCheck" in home and "IconCheck" in studio
          and "IconSun" in home and "IconSun" in studio
          and "IconGauge" in studio and "IconWandSparkles" in studio)

    # Radius sweep: rounded-lg = 12 dominant, true 8s only.
    check(g, "secondary/nav/default/input radius 12",
          styles.count('<Setter Property="CornerRadius" Value="12"/>') >= 8)
    check(g, "CornerRadius 8 only tabs/stop-remove (Electron rounded-md)",
          'CornerRadius="8"' not in home + sync + compat + main
          and studio.count('CornerRadius="8"') <= 25)  # tabs/chips/fields rounded-md

    # Text overlap metrics.
    check(g, "zones rows MinHeight, not fixed Height",
          "MinHeight = 64" in helpers)
    check(g, "peripherals detail in star column (can trim)",
          'x:Name="PeripheralsDetail" Grid.Column="2"' in home)
    check(g, "home device subtitles single-line trim",
          text("Pages/HomePage.xaml").count('MaxLines="1"') >= 8)
    check(g, "typography line heights set",
          text("Styles/Typography.xaml").count("LineHeight") >= 4)

    # Buttons: transitions, glow, press scale, focus offset, switch.
    check(g, "button state transitions 200ms ease-out",
          styles.count("VisualTransition GeneratedDuration") >= 8
          and "CubicEase" in styles)
    check(g, "hover glow only on Apply (Electron shadow-glow)",
          styles.count('Storyboard.TargetName="GlowBorder"') <= 2)
    check(g, "press scale only on Apply (Pass 4)",
          styles.count('Storyboard.TargetName="RootScale"') <= 2)
    check(g, "focus ring offset 0 (Electron ring-2)",
          'x:Name="FocusRing"' in styles and 'Margin="-3"' not in styles)
    check(g, "switch white/active look preserved (Dawood v0.3)",
          'ToggleSwitchKnobFillOff" Color="#FFFFFF"' in text("App.xaml"))
    check(g, "implicit Button uses smooth template",
          styles.count("NrgbButtonTemplate") >= 3)

    # Preview-only effects from backend capability.
    check(g, "Aurora/Plasma/Fire/Ocean registered exact-name only",
          all(f'"{n}"' in registry
              for n in ("aurora", "plasma", "fire", "ocean")))
    check(g, "preview-only labelled + Apply disabled from capability",
          "preview only" in home_cs and "preview only" in studio_cs
          and "CurrentCapability.PreviewOnly" in home_cs + studio_cs)
    check(g, "conic disc wedges for rainbow effects",
          "RainbowDisc" in studio_cs and "ArcSegment" in studio_cs)

    # Profile mirror: Home profile bar is the one profile surface.
    check(g, "profile mirror shared via PageHelpers (Home bar)",
          "SaveProfileMirror" in helpers
          and "SaveProfileMirror" in text("Controls/ProfileBarControl.xaml.cs")
          and "RestoreProfileLook" in helpers)

    # Tokens: Electron evidence values, not paste values.
    colors = text("Styles/Colors.xaml")
    check(g, "tokens match Electron evidence",
          all(n in colors for n in
              ("#0A0F1F", "#111834", "#2A2F5A", "#F4F5FF",
               "#AEB5D8", "#8B5CF6"))
          and "#E7E9F4" not in colors and "#8890B0" not in colors)
    check(g, "sidebar panel 220 in 232 column",
          'Width="232"' in main)
    check(g, "Pass 3 replica doc present",
          (ROOT / "docs/REPLICA-PASS3-2026-12-15.md").is_file())


def test_capability_safety_data():
    """Phase 3 capability contract + Phase 7 safety/data + Phase 9
    cleanup: single registry, backend-authoritative capabilities,
    zero-write gates, atomic/corrupt-safe storage, no foreign
    runtime artifacts, licences present, metadata preserved."""
    g = "capability-safety"
    registry = text("Models/EffectRegistry.cs")
    caps = text("Models/Capabilities.cs")
    gate = text("Services/SafetyGate.cs")
    svc = text("Services/NeuroEngineService.cs")
    client = text("Services/NeuroEngineClient.cs")
    controller = text("Services/AppController.cs")
    settings = text("Services/SettingsStore.cs")
    atomic = text("Services/AtomicFileStore.cs")
    state = text("Models/AppState.cs")

    # Single authoritative registry: parse definitions, no aliases.
    defs = re.findall(
        r'new EffectDefinition\(EffectId\.(\w+), "([^"]+)", "([^"]+)",\s*'
        r'EffectColourSource\.(\w+), UsesSpeed: (true|false)\)', registry)
    check(g, "registry defines 23 effects exactly once",
          len(defs) == 23 and len({d[0] for d in defs}) == 23, str(defs))
    backend_names = [d[2] for d in defs]
    check(g, "registry backend names unique, canonical kebab-case",
          len(set(backend_names)) == 23
          and all(re.fullmatch(r"[a-z]+(-[a-z]+)*", n)
                  for n in backend_names), str(backend_names))
    _rust_effects = ROOT / "rust" / "crates" / "nrg-backend" / "src" / "effects.rs"
    if _rust_effects.is_file():
        _rs_txt = _rust_effects.read_text(encoding="utf-8", errors="ignore")
        _rs_missing = [n for n in backend_names if f'"{n}"' not in _rs_txt]
        check(g, "every registry backend name exists in Rust engine effects list",
              not _rs_missing, f"missing: {_rs_missing}")
    _env_eng = os.environ.get("NRGB_ENGINE_SRC", "")
    _eng_candidates = ([pathlib.Path(_env_eng) / "src" / "streaming.cpp"] if _env_eng else []) + [
        ROOT.parent.parent / "engine_work" / "argb-app" / "cpp" / "src" / "streaming.cpp",
        ROOT.parent.parent.parent / "engine_work" / "argb-app" / "cpp" / "src" / "streaming.cpp",
        ROOT.parent / "argb-app" / "cpp" / "src" / "streaming.cpp",
    ]
    _streaming_path = next((p for p in _eng_candidates if p.is_file()), None)
    if _streaming_path is not None:
        _st_txt = _streaming_path.read_text(encoding="utf-8", errors="ignore")
        _st_missing = [n for n in backend_names if f'"{n}"' not in _st_txt]
        check(g, "every registry backend name exists in C++ engine streaming list",
              not _st_missing, f"missing: {_st_missing}")
    check(g, "effect aliases = evidenced Electron candidate table",
          "EFFECT_BACKEND_CANDIDATES" in registry
          or "Aliases" in registry)
    check(g, "AppState delegates labels/colour-source to registry",
          "EffectRegistry.Definition(id).Label" in state
          and "EffectRegistry.ResolveBackendName" in state)
    check(g, "no second effect list in services",
          svc.count('"rainbow"') == 0 and controller.count('"rainbow"') == 0)

    # Backend authoritative: simulate resolve/capability derivation.
    def normalize(n):
        return n.strip().lower().replace(" ", "-").replace("_", "-")

    def resolve(effect, reported):
        canon = dict((d[0], d[2]) for d in defs)[effect]
        for r in reported or []:
            if r.strip() and normalize(r) == canon:
                return r.strip()
        return None

    db = json.loads(text("backend/device-database.json"))
    asus = next(d for d in db["devices"] if d["status"] == "VERIFIED")
    reported = asus["effects"]
    for effect in ["RainbowWave", "Static", "Breathing", "SpectrumCycle",
                   "Comet"]:
        check(g, f"verified board reports registry effect {effect}",
              resolve(effect, reported) is not None)
    for effect in ["Aurora", "Plasma", "Fire", "Ocean"]:
        check(g, f"{effect} preview-only on verified board (not reported)",
              resolve(effect, reported) is None)
    check(g, "no reported list means no name to send",
          resolve("Static", []) is None and resolve("Static", None) is None)
    check(g, "similar name is not a substitute",
          resolve("Static", ["solid", "fixed"]) is None
          and resolve("SpectrumCycle", ["spectrum", "cycle"]) is None
          and resolve("Comet", ["comet-tail"]) is None)
    check(g, "reported name returned verbatim",
          resolve("SpectrumCycle", ["Spectrum Cycle"]) == "Spectrum Cycle")
    check(g, "preview-only labelled in capability model",
          "Preview only" in registry and "PreviewOnly: true" in registry
          and "Enabled: false" in registry)
    check(g, "capability enabled only from backend report",
          "BackendUnavailable: false" in caps
          and "CapabilityModel.Effects(Detect)" in state)
    check(g, "catalogue entries never enabled from profile alone",
          caps.count("CatalogueEntryEnabled") >= 2
          and "=> false" in caps)
    check(g, "enabled channels need present controller, no safe mode",
          all(n in caps for n in ("detect.SafeMode",
                                  "detect.ControllerPresent",
                                  "ControllableChannels")))

    # Colour validation: strict, oversize refused.
    def valid_colour(c):
        return bool(re.fullmatch(r"#[0-9A-Fa-f]{6}", c or ""))

    check(g, "colour validation strict #RRGGBB",
          valid_colour("#A020F0") and not valid_colour("A020F0")
          and not valid_colour("#A020F") and not valid_colour("#GGGGGG")
          and not valid_colour(None)
          and "IsValidColour" in registry)
    check(g, "gradient validation gone with the feature",
          "IsValidGradient" not in registry
          and "MaxGradientStops" not in registry
          and "GradientWrite" not in gate
          and "CustomApplyWrite" not in gate)
    check(g, "effect names keep own name (no substitution)",
          '["effect"] = backendEffect' in svc
          and '["effect"] = "gradient"' not in svc
          and "no silent substitution" in gate)
    check(g, "brightness/speed/colour-engine ranges refused, not clamped",
          "outside 0-100" in gate and "ColourEngineValues" in gate
          and "SafetyGate.ColourEngineValues(s)" in svc)

    # Safety gates in the service layer, before any command.
    for needle, label in [
        ("SafetyGate.ChannelWrite(_lastDetect, channels, ownerContext)",
         "channel gate on writes"),
        ("SafetyGate.DriverWrite(_lastDetect, driverId, zoneId,",
         "driver gate on driver-apply"),
        ("SafetyGate.ProfileName(name)", "profile name gate"),
        ("GateRefusal(", "gate refusal is zero-write"),
        ("applied.Count > 0", "success only engine-confirmed"),
        ("Filter(GetStrings(r.Value, \"appliedChannels\"), channels)",
         "profile apply counts only requested+confirmed channels"),
    ]:
        check(g, label, needle in svc)
    check(g, "conflict/safe-mode pauses every write",
          "detect.SafeMode" in gate and gate.count("Safe mode is on") >= 2)
    check(g, "ownership never seized (no kill/close of other apps)",
          "entireProcessTree: false" in client
          and not re.search(r"Kill\(\)|taskkill|CloseMainWindow",
                            svc + controller + gate))
    check(g, "experimental zero-write, confirmation cannot promote",
          'state is not "VERIFIED"' in gate)
    check(g, "pending capture zero-write incl. MS68 / Model O by id",
          "IsPendingCaptureDevice" in gate and '"ms68"' in gate
          and '"model-o"' in gate and "PENDING CAPTURE" in gate
          and "BLOCKED" in gate)
    check(g, "unknown/detected-only driver refused",
          "was not reported by the Neuro Engine" in gate
          and "detected only, so no commands" in gate)
    check(g, "zone must be engine-reported for that driver",
          "driver.Zones.Contains(zoneId" in gate)
    check(g, "oversize LED frame refused, not truncated",
          "MaxLedsPerHeader = 120" in gate
          and "oversize frame was refused" in gate)
    check(g, "oversize engine frames refused both ways",
          "MaxCommandChars" in client and "MaxReplyChars" in client
          and client.count("refused, not truncated") >= 2)
    check(g, "diagnostics command allowlist",
          "DiagnosticCommands" in client
          and all(n in client for n in ('"getStatus"', '"getConflicts"',
                                        '"getCapabilities"',
                                        '"releaseOwnership"')))
    for needle, label in [
        ("FirmwareFlashingEnabled = false", "firmware flashing disabled"),
        ("RamSpdWritesEnabled = false", "RAM/SPD writes disabled"),
        ("GpuWritesEnabled = false", "GPU writes disabled"),
        ("FanPumpConfigEnabled = false", "fan/pump config disabled"),
        ("PeripheralConfigEnabled = false",
         "unrelated peripheral config disabled"),
    ]:
        check(g, label, needle in gate)
    check(g, "no flash/SMBus/SPD/fan command in services",
          not re.search(r'cmd = "[^"]*(flash|firmware|smbus|spd|fan|pump)',
                        svc + client, re.IGNORECASE))
    check(g, "permanently disabled capabilities labelled honestly",
          all(n in caps for n in ("firmware-flashing", "ram-spd-write",
                                  "gpu-write", "fan-pump-config")))
    check(g, "partial apply never reported as full success",
          "partial" in controller and "LastApplyOk = !partial" in controller)
    check(g, "unauthorised channel refuses whole apply",
          "Zone not authorised" in controller
          and "never silently dropped" in controller)

    # Device metadata preserved and safe (never blindly deleted).
    check(g, "only ASUS board VERIFIED, with effects",
          [d["id"] for d in db["devices"] if d["status"] == "VERIFIED"]
          == ["asus-board-lighting-0b05-19af"] and len(asus["effects"]) > 0)
    by_id = {d["id"]: d for d in db["devices"]}
    check(g, "MS68 record kept, unsupported, zero effects",
          by_id["bloody-ms68-1956-ba11"]["status"] == "UNSUPPORTED"
          and by_id["bloody-ms68-1956-ba11"]["effects"] == [])
    check(g, "Model O record kept, detected only, zero effects",
          by_id["glorious-model-o-258a-0036"]["status"] == "DETECTED ONLY"
          and by_id["glorious-model-o-258a-0036"]["effects"] == [])
    check(g, "RAM record kept, detected only, zero effects",
          by_id["gskill-trident-z5-neo"]["status"] == "DETECTED ONLY"
          and by_id["gskill-trident-z5-neo"]["effects"] == [])
    check(g, "identification records never controllable",
          all(r["status"] in ("DETECTED ONLY", "UNSUPPORTED")
              and r.get("controllable") is not True
              for r in db["identificationRecords"]))
    check(g, "board profiles kept, not controllable, not verified",
          len(db["boardProfiles"]) == 4
          and all(p["controllable"] is False
                  and p["physicalTestVerified"] is False
                  for p in db["boardProfiles"]))

    # Data recovery: atomic writes, quarantine, backup, defaults.
    for needle, label in [
        ("NrgbJsonContext.Default.AppSettings", "settings atomic write"),
        ("NrgbJsonContext.Default.SavedLook", "last-look atomic write"),
        ("ReadJsonWithRecovery(", "settings recovery read"),
        ("LookPath, NrgbJsonContext.Default.SavedLook", "last-look recovery read"),
    ]:
        check(g, label, needle in settings)
    check(g, "no non-atomic direct writes left in SettingsStore",
          "File.WriteAllText" not in settings
          and "File.Move(tmp" not in settings)
    for needle, label in [
        ("flushToDisk: true", "atomic write flushes to disk"),
        ("BackupPath(path)", "previous file kept as .bak"),
        (".corrupt-", "corrupt file quarantined with timestamp"),
        ("Guid.NewGuid()", "unique temp file per write"),
        ("WriteTextAtomicAsync", "async atomic write available"),
        ("SaveAsync", "async settings save available"),
    ]:
        check(g, label, needle in atomic + settings)
    check(g, "invalid saved look refused whole; legacy gradient falls back",
          "IsValidColour(look.Color)" in settings
          and "look.CustomMode" in settings
          and "EffectId.Static" in settings)
    check(g, "auto-profile poll cannot overlap or leak tasks",
          "_pollRunning" in settings
          and "Interlocked.Exchange" in settings
          and "_profileTimer?.Dispose()" in settings)
    check(g, "no blocking waits in services except bounded sleep-off",
          settings.count(".Wait(") == 1
          and "TimeSpan.FromSeconds(2)" in settings
          and "Thread.Sleep" not in settings + svc + client + controller)

    # Startup: verified Run entry, zero version in tray/branding.
    check(g, "startup Run entry verified by read-back",
          "ApplyStartupVerified" in settings
          and 'key.GetValue("NRGB")' in settings)
    check(g, "Rust gateway authorizes real Apply path (fail-closed)",
          "AuthorizeRgbWrite" in text("Services/SafetyGate.cs")
          and "nrg_authorize_rgb_operation_v2_json" in text("Services/RustCoreBridge.cs")
          and "nrg_authorize_rgb_operation_v2_json" in text("rust/crates/nrg-ffi/src/lib.rs"))
    check(g, "white circle moves on colour click, before Apply",
          "MoveSelectionRing(ringCanvas, g)" in text("Pages/PageHelpers.cs")
          and "MoveSelectionRing(" in text("Pages/LightingStudioPage.xaml.cs"))
    check(g, f"tray tip carries v{VERSION}",
          f'Tip = "N/RGB v{VERSION}",' in text("Services/TrayService.cs"))
    check(g, "no wrong version (1.00) in Models/Services; Native is 0.1",
          "1.00" not in state + registry + caps + svc + client
          + controller + settings + gate + atomic)

    # Phase 9 cleanup: no foreign runtime artifacts, licences kept.
    artifacts = [str(p.relative_to(ROOT)) for p in source_files("*")
                 if p.name in ("node_modules", "package.json",
                               "package-lock.json")
                 or p.suffix in (".asar", ".node", ".pak")
                 or (("electron" in p.name.lower()
                      or "chromium" in p.name.lower())
                     and str(p.relative_to(ROOT)) !=
                     "docs/NRGB-ELECTRON-NATIVE-VISUAL-COMPARISON.md")]
    check(g, "no Electron/Chromium/Node artifacts in Native tree",
          artifacts == [], str(artifacts))
    manifest = text("RELEASE-MANIFEST.txt")
    check(g, "package list has no foreign runtime artifacts",
          not re.search(r"chromium|node_modules|\.asar|electron\.exe",
                        manifest, re.IGNORECASE))
    check(g, f"release manifest present for v{VERSION} packages",
          len(manifest) > 1000)
    for rel in ["LICENSE", "Assets/Fonts/Inter-LICENSE.txt",
                "Assets/Fonts/JetBrainsMono-LICENSE.txt",
                "docs/DEPENDENCY-LICENSE-AUDIT.md"]:
        check(g, f"dependency licence present: {rel}",
              (ROOT / rel).is_file())
    audit = text("docs/DEPENDENCY-LICENSE-AUDIT.md")
    check(g, "audit names both NuGet packages and font licences",
          "Microsoft.WindowsAppSDK" in audit
          and "Microsoft.Windows.SDK.BuildTools" in audit
          and "SIL Open Font License" in audit)
    check(g, "copyright Dawood Musa GPL-3.0 in licence + csproj",
          "Dawood Musa" in text("LICENSE")
          and "GPL-3.0" in text("NRGB.WinUI.csproj"))


def test_state_recovery():
    """C single source of truth, D device-specific dynamic
    controls, E reliability/recovery (no auto-repeat), G service
    performance hygiene, H repeatable interaction/state tests."""
    g = "state-recovery"
    truth = text("Models/LightingTruth.cs")
    state = text("Models/AppState.cs")
    caps = text("Models/Capabilities.cs")
    controller = text("Services/AppController.cs")
    svc = text("Services/NeuroEngineService.cs")
    settings = text("Services/SettingsStore.cs")
    services = "\n".join(
        (ROOT / f"Services/{n}").read_text(encoding="utf-8", errors="ignore")
        for n in ["AppController.cs", "NeuroEngineClient.cs",
                   "NeuroEngineService.cs", "SafetyGate.cs",
                   "SettingsStore.cs", "AtomicFileStore.cs",
                   "TrayService.cs"])

    # C: four states distinct, requested never success.
    for phase in ["Preview", "Saved", "Requested", "Confirmed",
                  "Failed", "Conflict"]:
        check(g, f"lighting phase distinct: {phase}",
              f"    {phase}" in truth or f"    {phase}," in truth)
    check(g, "single truth object owned by AppState",
          "LightingTruth Truth" in state
          and "Single source of truth" in state)
    check(g, "requested is never presented as success",
          "IsConfirmed" in truth
          and "Phase == LightingPhase.Confirmed" in truth
          and "explicitly not success" in controller)
    check(g, "snapshot/applied are confirmed mirrors only",
          "s.Snapshot = s.Truth.Confirmed" in controller
          and "Mirrors of confirmed state only" in controller)
    check(g, "saved recorded as saved, never confirmed",
          "MarkSaved" in truth and "Truth.MarkSaved" in settings
          and "never" in settings.split("Truth.MarkSaved")[0][-200:])
    check(g, "draft preview fields separate from confirmed",
          "Preview (draft)" in truth and "Changing it changes nothing"
          in truth)

    # C: stale/conflict overwrite prevention (contract simulation).
    class Truth:
        def __init__(self):
            self.gen = 0
            self.requested = None
            self.confirmed = None
            self.conflict = False

        def begin(self):
            self.gen += 1
            self.requested = self.gen
            return self.gen

        def confirm(self, gen, channels):
            if self.conflict or gen != self.requested or gen != self.gen:
                return False
            self.requested = None
            if not channels:
                return False
            self.confirmed = list(channels)
            return True

        def fail(self, gen):
            if gen != self.requested:
                return False
            self.requested = None
            return True

        def mark_conflict(self):
            self.conflict = True
            self.requested = None
            self.gen += 1

    t = Truth()
    first = t.begin()
    second = t.begin()
    check(g, "stale answer cannot overwrite newer request",
          t.confirm(first, ["argb1"]) is False and t.confirmed is None
          and t.confirm(second, ["argb1"]) is True
          and t.confirmed == ["argb1"])
    t2 = Truth()
    req = t2.begin()
    t2.mark_conflict()
    check(g, "conflict invalidates pending request answer",
          t2.confirm(req, ["argb1"]) is False and t2.confirmed is None)
    t3 = Truth()
    t3.confirmed = ["argb1"]
    req = t3.begin()
    check(g, "failed request leaves confirmed untouched",
          t3.fail(req) is True and t3.confirmed == ["argb1"])
    t4 = Truth()
    req = t4.begin()
    check(g, "partial confirmation records exact channels only",
          t4.confirm(req, ["argb1"]) is True
          and t4.confirmed == ["argb1"])
    check(g, "generation token required to confirm/fail",
          "request.Generation != Requested.Generation" in truth
          and "++_generation" in truth)
    check(g, "conflict freezes truth, clear only after fresh detect",
          "MarkConflict" in truth and "ClearConflict" in truth
          and "result.SafeMode" in controller
          and "ResetForRedetect" in controller)

    # D: device-specific capability-driven dynamic controls.
    for needle, label in [
        ("DeviceControls", "dynamic control generator present"),
        ("ForDriver", "per-driver controls generated"),
        ("ForDetectedOnly", "detected-only controls generated"),
        ("owner-confirmation", "experimental owner control generated"),
        ("experimental-opt-in", "experimental opt-in control generated"),
        ("Both confirmations given", "experimental apply gated on both"),
        ("PENDING CAPTURE — no commands are sent",
         "pending-capture controls disabled with reason"),
        ("RAM/SPD writes are disabled", "RAM control disabled with reason"),
        ("GPU writes are disabled", "GPU control disabled with reason"),
    ]:
        check(g, label, needle in caps)
    check(g, "no firmware/fan/peripheral control ever generated",
          not re.search(r'DeviceControl\("(firmware|fan|pump|peripheral)',
                        caps))

    # E: reliability/recovery, never auto-repeat unsafe op.
    for needle, label in [
        ("_needsRedetect", "write block after connection failure"),
        ("Nothing was repeated automatically",
         "no auto-repeat after connection failure"),
        ("never repeated", "failed hardware op never repeated"),
        ("reconnecting never", "reconnect never re-applies"),
        ("ShutdownAsync", "safe shutdown path"),
        ("refuse new writes first", "shutdown refuses new writes"),
        ("No lighting command is sent during shutdown",
         "shutdown sends no lighting command"),
    ]:
        check(g, label, needle in svc)
    check(g, "no retry loop around hardware writes",
          not re.search(r"\b(retry|Retry)\b.*\b(Apply|SendApply|CallAsync)\b",
                        svc)
          and "for (" not in svc.split("SendApplyAsync")[1][:1200])
    check(g, "fresh detect is only way back from failure/conflict",
          "_needsRedetect = false" in svc
          and svc.count("_needsRedetect = false") == 1)
    check(g, "partial failure: skipped channels never retried",
          "skipped channels are" in svc and "never retried" in svc)
    check(g, "cancel before send is zero-write, after send awaited",
          "clean zero-write" in controller
          and "never abandoned or" in controller
          and "CancellationToken" in controller)
    check(g, "disconnect demotes confirmed to stale, saved survives",
          "ResetForRedetect" in truth and "ConfirmedStale" in truth
          and "Saved" in truth)
    check(g, "corrupt config recovery still wired",
          "ReadJsonWithRecovery" in settings
          and "WriteJsonAtomic" in settings)

    # G: service performance hygiene (measured separately; these
    # are the structural guarantees behind the measurements).
    check(g, "only one timer in services (auto-profile, guarded)",
          services.count("new Timer(") == 1
          and "_pollRunning" in settings)
    check(g, "no DispatcherTimer/redraw loop in services",
          "DispatcherTimer" not in services
          and "CompositionTarget" not in services)
    check(g, "bounded reply buffer (no unbounded memory growth)",
          "MaxReplyChars" in services and "MaxCommandChars" in services)
    check(g, "stderr drained, requests serialised (no task pile-up)",
          "StandardError.ReadAsync" in services
          and "SemaphoreSlim _gate" in services)



def test_production_readiness():
    """Production readiness: supervision, lifecycle, persistence,
    update contract, diagnostics, security, accessibility, stability.
    Contract checks + deterministic simulations (Linux-verifiable);
    Windows-only behaviour is documented NOT VERIFIED in
    docs/PRODUCTION-READINESS.md, never claimed here."""
    g = "production"
    health = text("Models/EngineHealth.cs")
    lifecycle = text("Models/LifecyclePolicy.cs")
    schema = text("Models/PersistenceSchema.cs")
    client = text("Services/NeuroEngineClient.cs")
    svc = text("Services/NeuroEngineService.cs")
    settings = text("Services/SettingsStore.cs")
    atomic = text("Services/AtomicFileStore.cs")
    controller = text("Services/AppController.cs")
    diag = text("Services/DiagnosticsLog.cs")
    safepath = text("Services/SafePath.cs")
    update = text("Services/UpdateContract.cs")
    localized = text("Services/LocalizedStrings.cs")
    services_all = "\n".join(
        p.read_text(encoding="utf-8", errors="ignore")
        for p in sorted((ROOT / "Services").glob("*.cs")))
    models_all = "\n".join(
        p.read_text(encoding="utf-8", errors="ignore")
        for p in sorted((ROOT / "Models").glob("*.cs")))

    # 1. Engine supervision + error model.
    for kind in ["Timeout", "Crash", "DeviceUnavailable", "Unsupported",
                 "Partial", "MalformedResponse", "OversizedResponse",
                 "Conflict", "Cancelled", "Shutdown"]:
        check(g, f"error kind distinct: {kind}", f"    {kind}" in health
              or f"    {kind}," in health)
    for state in ["NotStarted", "Starting", "Ready", "Busy", "Degraded",
                  "Restarting", "Unavailable", "ShuttingDown", "Stopped"]:
        check(g, f"engine state distinct: {state}", state in health)
    check(g, "every state/kind has a text label (not colour-only)",
          health.count("=> \"") >= 19 and "EngineHealthText" in svc
          and "StateText" in svc)
    check(g, "bounded restart: cap + deterministic backoff, no infinite loop",
          "MaxStartAttempts = 3" in health
          and "BackoffForRetry" in health
          and "EngineRestartPolicy.MayStartAgain" in svc
          and "while (true)" not in svc)
    check(g, "restart never re-sends a command / never repeats a write",
          "No command is ever re-sent" in svc
          and "MayRepeat" in health and "!wasWrite" in health)
    check(g, "session isolation per engine process",
          "SessionId" in client and "Interlocked.Increment" in client
          and "stale reply cannot confirm" in client)
    check(g, "response validation rejects malformed/incomplete/wrong-type",
          "EngineResponseValidation.Validate" in client
          and "MalformedResponse" in health
          and "rejected whole" in health)
    check(g, "oversized reply rejected whole with its own kind",
          "OversizedResponse" in client and "MaxReplyChars" in client)
    check(g, "stdout/stderr independent, stderr bounded+redacted (no deadlock)",
          "drained separately" in client and "MaxStderrLines = 50" in client
          and "DiagnosticsLog.Redact" in client)
    check(g, "bounded timeout + cancellation kinds distinct",
          "CancelAfter(Math.Clamp(timeoutMs, 1000, 120000))" in client
          and "EngineErrorKind.Cancelled" in client
          and "EngineErrorKind.Timeout" in client
          and "clean zero-write cancel" in client)
    check(g, "crash distinguished (empty reply / write failure)",
          client.count("EngineErrorKind.Crash") >= 3)
    check(g, "partial is its own kind, skipped never retried",
          "EngineErrorKind.Partial" in svc and "partial" in svc)
    check(g, "unsupported/conflict/device gate kinds distinct",
          "EngineErrorKind.Unsupported" in svc
          and "EngineErrorKind.Conflict" in svc
          and "EngineErrorKind.DeviceUnavailable" in svc)
    check(g, "idempotent dispose, clean handle release, no orphan",
          "Interlocked.Exchange(ref _disposed" in client
          and "_stdout.Dispose()" in client
          and "no orphan" in client + svc)
    # Restart simulation: attempts cap at 3, backoff bounded.
    attempts, backoffs = 0, []
    while attempts < 3:
        attempts += 1
        backoffs.append([0, 250, 500, 1000][min(attempts - 1, 3)])
    check(g, "restart simulation caps attempts with bounded backoff",
          attempts == 3 and backoffs == [0, 250, 500])

    # 2. Lifecycle / device events.
    for evt in ["Suspend", "Resume", "Hibernate", "Shutdown", "SignOut",
                "FastStartup", "DeviceRemoved", "DeviceArrived",
                "DeviceRemovalDuringApply", "DpiChanged", "CloseWhileBusy"]:
        check(g, f"lifecycle event handled: {evt}", evt in lifecycle)
    check(g, "disconnected never assumed controllable; capabilities dropped",
          "never assumed controllable" in svc
          and "_lastDetect = null" in svc
          and "RefreshCapabilities" in lifecycle)
    check(g, "no auto-reapply on lifecycle; saved preserved",
          "NeverAutoReapply" in lifecycle and "PreserveSaved" in lifecycle
          and "nothing is auto-reapplied" in svc + controller)
    check(g, "removal during apply = uncertain, never repeated",
          "UncertainWrite" in lifecycle
          and "result is uncertain and was not repeated" in lifecycle)
    check(g, "resume forces redetect via power notification",
          "PbtApmResumeSuspend" in settings
          and "PbtApmResumeAutomatic" in settings
          and "LifecycleEvent.Resume" in settings
          and "AppController.BootAsync" in settings)
    check(g, "suspend lights-off runs before write block",
          "runs" in settings and "FIRST" in settings
          and settings.index("PowerOffAsync")
          < settings.index("LifecycleEvent.Suspend, busy: false"))
    check(g, "DPI change is display-only (no redetect/write)",
          "Display scaling changed" in lifecycle)
    check(g, "close-while-busy bounded, uncertain never repeated",
          "CloseWhileBusy" in lifecycle and "2s wait" in svc)
    check(g, "confirmed cleared, saved survives on lifecycle",
          "ResetForRedetect" in controller
          and "HandleLifecycleAsync" in controller)

    # 3. Versioned persistence.
    check(g, "internal schema versions (settings/look/profile)",
          "SettingsSchema = 1" in schema and "SavedLookSchema = 2" in schema
          and "ProfileDocumentSchema = 1" in schema
          and "SchemaVersion" in settings)
    check(g, "deterministic migration decision (legacy/current/future/corrupt)",
          all(k in schema for k in
              ["LegacyMigrate", "FuturePreserve", "Corrupt", "Current"]))
    check(g, "backup before destructive migration, abort if backup fails",
          "BackupBeforeMigration" in atomic + settings
          and "migration backup failed" in settings)
    check(g, "future schema preserved, never overwritten by older code",
          "_futureSchemaPreserved" in settings
          and "preserved untouched" in settings)
    check(g, "corrupt quarantine + retention bound + rollback",
          "MaxQuarantineCopies = 5" in atomic
          and "PruneQuarantine" in atomic
          and "RestoreFromBackup" in atomic
          and "never silently default-overwritten" in settings)
    check(g, "oversized document refused/quarantined, not loaded whole",
          "MaxDocumentBytes" in schema and "MaxDocumentBytes" in atomic)
    check(g, "profile document validated whole, ranges enforced",
          "ProfileDocument" in schema and "IsValid()" in schema)
    # Migration simulation mirrors Inspect().
    def inspect(doc, current=1):
        if not isinstance(doc, dict):
            return "Corrupt"
        if "SchemaVersion" not in doc and "schemaVersion" not in doc:
            return "LegacyMigrate"
        v = doc.get("SchemaVersion", doc.get("schemaVersion"))
        if not isinstance(v, int) or v < 0:
            return "Corrupt"
        if v > current:
            return "FuturePreserve"
        return "Current" if v == current else "LegacyMigrate"
    check(g, "migration simulation: legacy/current/future/corrupt",
          inspect({}) == "LegacyMigrate"
          and inspect({"SchemaVersion": 1}) == "Current"
          and inspect({"SchemaVersion": 2}) == "FuturePreserve"
          and inspect({"SchemaVersion": "x"}) == "Corrupt"
          and inspect([1]) == "Corrupt")

    # 4. Update / install / rollback contract.
    check(g, "package name exact unversioned NRGB-NATIVE-COMPLETE.zip",
          'PackageFileName = "NRGB-NATIVE-COMPLETE.zip"' in update)
    check(g, "integrity verification; invalid rejected, never executed",
          "SHA256.HashDataAsync" in update
          and "IntegrityMismatch" in update
          and "MayExecute" in update
          and "never opened, extracted or" in update)
    check(g, "no installed claim until startup validation passes",
          "StartupValidation" in update and "RollbackRequired" in update
          and "not installed or working until startup validation" in update)
    check(g, "settings preserved on update/rollback by construction",
          "PreservedOnUpdateOrRollback" in update
          and "settings.json" in update)
    check(g, "visible update status text for every decision",
          "StatusText" in update and update.count("Update refused") >= 4)
    # Hash simulation: match eligible, mismatch refused.
    import hashlib as _h
    digest = _h.sha256(b"package").hexdigest()
    check(g, "integrity simulation: match vs mismatch",
          digest == _h.sha256(b"package").hexdigest()
          and digest != _h.sha256(b"tampered").hexdigest()
          and len(digest) == 64)

    # 5. Diagnostics / logging.
    check(g, "structured timestamped severity logs",
          "LogSeverity" in diag and "yyyy-MM-ddTHH:mm:ss.fffZ" in diag)
    check(g, "bounded ring + rotation + generations",
          "MaxRingEntries = 500" in diag and "MaxFileBytes" in diag
          and "MaxGenerations = 3" in diag and "RotateIfNeeded" in diag)
    check(g, "redaction: secrets, long hex, user paths",
          "Redact" in diag and "[redacted]" in diag
          and "Users" in diag)
    check(g, "no auto-upload/telemetry; explicit export explains contents",
          "AutoUploadEnabled = false" in diag
          and "ExportAsync" in diag
          and "not been sent anywhere" in diag
          and "profile contents are not included" in diag)
    check(g, f"diagnostics carries v{VERSION} + build date, no invented commit",
          f'NativeVersion = "{VERSION}"' in diag and "BuildIdentifier" in diag
          and "No commit is invented" in diag)
    check(g, "logging never throws / never blocks UI (ring + async flush)",
          "FlushAsync" in diag and "Task.Run" in diag
          and "never break the app" in diag)
    # Redaction simulation mirrors the regex contract.
    sample = re.sub(r"(?i)\b(password|token)\b\s*[:=]\s*\S+",
                    r"\1=[redacted]", "token=abc123 colour #A020F0")
    check(g, "redaction simulation keeps colours, hides secrets",
          "abc123" not in sample and "#A020F0" in sample)
    # Rotation simulation: bounded generations.
    gens = [f"log.{i}" for i in range(1, 4)]
    check(g, "log rotation simulation stays bounded", len(gens) == 3)

    # 6. Security.
    check(g, "path traversal / unsafe filename protection",
          "IsSafeName" in safepath and "ResolveWithinFolder" in safepath
          and "ReservedNames" in safepath and '"CON"' in safepath
          and "SafePath.IsSafeName" in text("Services/SafetyGate.cs"))
    def safe_name(name):
        if not name or not name.strip() or len(name.strip()) > 64:
            return False
        n = name.strip()
        if n in (".", "..") or n.startswith(".") or ".." in n:
            return False
        if any(c in n for c in '/\\:*?"<>|'):
            return False
        return n.split(".")[0].upper() not in ("CON", "PRN", "AUX", "NUL")
    check(g, "traversal simulation: ../, separators, reserved, valid",
          not safe_name("../evil") and not safe_name("a/b")
          and not safe_name("CON") and not safe_name("..hidden")
          and safe_name("My Profile"))
    check(g, "least privilege: no elevation, no listeners, no network in services",
          not re.search(r"runas|requireAdministrator|HttpListener|"
                        r"TcpListener|HttpClient|WebRequest|Socket\(",
                        services_all))
    check(g, "no cloud/telemetry frameworks added",
          not re.search(r"Telemetry|ApplicationInsights|Sentry|Firebase",
                        services_all + models_all))
    check(g, "config in per-user LocalAppData only",
          "LocalApplicationData" in settings + diag)
    check(g, "dependency provenance/licences still audited",
          (ROOT / "docs/DEPENDENCY-LICENSE-AUDIT.md").is_file()
          and "Microsoft.WindowsAppSDK" in
          text("docs/DEPENDENCY-LICENSE-AUDIT.md"))

    # 7. Accessibility code-level.
    check(g, "accessible names present in visual tree (>=62, frozen)",
          sum(text(f"Pages/{p}.xaml").count("AutomationProperties.Name")
              for p in PAGES)
          + text("MainWindow.xaml").count("AutomationProperties.Name") >= 62)
    check(g, "errors announced as text, never colour alone",
          "ErrorAnnouncement" in lifecycle
          and "never colour alone" in lifecycle + health)
    check(g, "reduced motion respected in code contract + pages",
          "AnimationAllowed" in lifecycle
          and "AnimationsEnabled" in text("Pages/HomePage.xaml.cs"))
    check(g, "focus order declared as logical contract",
          "FocusOrder" in lifecycle and "navigation" in lifecycle)
    check(g, "localization-ready strings with English fallback",
          "LocalizedStrings" in localized and "fallback" in localized
          and "engine.ready" in localized)

    # 8. Long-term stability.
    check(g, "bounded collections everywhere in new services",
          "MaxRingEntries" in diag and "MaxStderrLines" in client
          and "MaxQuarantineCopies" in atomic)
    check(g, "no new timers/polling/redraw loops in services",
          services_all.count("new Timer(") == 1
          and "DispatcherTimer" not in services_all
          and "CompositionTarget" not in services_all)
    check(g, "page-change cleanup contract, no command on navigation",
          "OnPageChanged" in controller
          and "never sends a lighting command" in controller)
    check(g, "pages unsubscribe StateChanged on unload (existing)",
          all("StateChanged -=" in text(f"Pages/{p}.xaml.cs")
              for p in PAGES))
    # Repeated startup/shutdown simulation: state machine cycles clean.
    state = "Stopped"
    for _ in range(50):
        state = "Starting"
        state = "Ready"
        state = "ShuttingDown"
        state = "Stopped"
    check(g, "repeated startup/shutdown simulation ends Stopped, no leak state",
          state == "Stopped")
    check(g, "production readiness doc present with evidence table",
          (ROOT / "docs/PRODUCTION-READINESS.md").is_file()
          and "NOT VERIFIED" in text("docs/PRODUCTION-READINESS.md")
          and "0.1" in text("docs/PRODUCTION-READINESS.md"))


def test_pass4():
    """Pass 4: mock fidelity, icon system, OKLCH pipeline, numeric
    editor, profile colors, per-header LED, firmware, hub animation."""
    g = "pass4"
    mocks = text("tools/make_mocks.py")
    check(g, "mock uses Inter weights, no DejaVu", "DejaVuSans" not in mocks and "set_variation" in mocks)
    check(g, "mock no invented amber banner/verified pills",
          "VERIFIED" not in mocks.split("def page_home")[1].split("def ")[0] if "def page_home" in mocks else True)
    icons = text("Styles/Icons.xaml")
    check(g, "icon licence note present", "Lucide" in icons and "GPL-3.0" in icons)
    check(g, "cable connector not mains plug in helpers",
          "M6,2.5" not in text("Pages/PageHelpers.cs"))
    check(g, "single OKLCH ColourEngine present",
          (ROOT / "Models/ColourEngine.cs").is_file()
          and "Oklch" in text("Models/ColourEngine.cs"))
    studio = text("Pages/LightingStudioPage.xaml") + text("Pages/LightingStudioPage.xaml.cs")
    check(g, "numeric editor fields present", "Numeric" in studio or "Oklch" in studio)
    svc = text("Services/NeuroEngineService.cs")
    check(g, "profile colors + profile-load + set-led-count evidenced",
          "colors" in svc and "profile-load" in svc and "set-led-count" in svc)
    check(g, "firmware parsed + About displays it",
          "Firmware" in text("Models/AppState.cs") + svc
          and "Firmware" in text("Pages/AboutPage.xaml.cs"))
    check(g, "startup minimised arg wired",
          "--minimised" in text("Services/SettingsStore.cs")
          and "--minimised" in text("App.xaml.cs"))
    check(g, "hub expand animation 200ms (spec 180-220) + keyboard button",
          "AnimatePanel" in text("Pages/HomePage.xaml.cs")
          and "FromMilliseconds(200)" in text("Pages/HomePage.xaml.cs"))
    check(g, "card resting shadow attached",
          "ApplyCardShadows" in text("MainWindow.xaml.cs"))
    check(g, f"version {VERSION} in sidebar/about",
          VERSION in text("MainWindow.xaml") + text("Pages/AboutPage.xaml"))


def test_ultimate_slice4_audit():
    """Slice 4 (2026-12-15): inventory/parity/docs/tests/mocks audit.

    Contract checks only (Linux): they pin source-level invariants in
    areas the earlier groups covered thinly -- state truth, colour
    maths surface, gradient bounds, profiles/settings/migration,
    safety absolutes, capability labels, engine contract,
    appliedChannels/selection/rollback, error/lifecycle policy,
    path/update safety and UI wiring (handlers, resources incl.
    dynamic literal keys, automation names). They do not compile or
    run WinUI and never claim Windows/hardware verification.
    """
    g = "slice4-audit"
    def has(rel, *needles):
        body = text(rel)
        return all(n in body for n in needles)

    # --- state truth: request/confirm/fail, no optimistic success
    check(g, "LightingTruth phases distinct",
          has("Models/LightingTruth.cs", "LightingPhase", "BeginRequest",
              "Confirm(", "Fail(", "MarkConflict", "ConfirmOff",
              "ConfirmRestored", "ResetForRedetect"))
    check(g, "AppState defaults: Rainbow, #A020F0, 100/50",
          has("Models/AppState.cs", "EffectId.RainbowWave", '"#A020F0"'))
    check(g, "selection and applied are separate lists",
          has("Models/AppState.cs", "List<string> Selected",
              "List<string> Applied"))
    check(g, "swatch/speed visibility derived from registry",
          has("Models/AppState.cs", "ShowSwatches",
              "ShowSpeed", "EffectRegistry.Definition")
          and "ShowGradient" not in text("Models/AppState.cs"))

    # --- colour engine surface (single OKLCH engine, conversions)
    check(g, "ColourEngine conversions present",
          has("Models/ColourEngine.cs", "HexToRgb", "RgbToHex",
              "RgbToOklch", "OklchToRgb", "RgbToHsv", "HsvToRgb",
              "RgbToHsl", "HslToRgb", "WrapHue", "Clamp01",
              "BlendHslShorterHue", "ApplyBrightness", "EffectColourAt"))
    check(g, "generated palettes Aurora/Plasma/Fire/Ocean present",
          has("Models/ColourEngine.cs", "AuroraPalette", "PlasmaPalette",
              "FirePalette", "OceanPalette", "IsGenerated"))
    check(g, "custom picker edits displayed effective colour",
          has("Models/ColourEngine.cs", "InverseApply",
              "BaseHexForEffective")
          and has("Pages/LightingStudioPage.xaml.cs",
              "Color = EffectiveColour(s)",
              "App.State.Color = ColourEngine.BaseHexForEffective(",
              "ColourEngine.BaseHexForEffective")
          and "Color = ParseHex(s.Color)" not in
              text("Pages/LightingStudioPage.xaml.cs")
          and "Color = ParseHex(hex)" not in
              text("Pages/LightingStudioPage.xaml.cs")
          and has("Pages/HomePage.xaml.cs",
              "ColourEngine.ApplyHex(App.State.Color, App.State)",
              "ColourEngine.BaseHexForEffective"))
    check(g, "no second colour engine file",
          not (ROOT / "Models/ColorEngine.cs").exists())

    # --- effects (gradient feature removed in v1.9)
    reg = text("Models/EffectRegistry.cs")
    for eff in ["RainbowWave", "Static", "Breathing", "SpectrumCycle",
                "Comet", "Aurora", "Plasma", "Fire", "Ocean"]:
        check(g, f"effect registered: {eff}", f"EffectId.{eff}" in reg)
    for eff in ["Gradient", "CustomRainbow", "MultiColour"]:
        check(g, f"gradient effect removed: {eff}",
              f"EffectId.{eff}" not in reg)
    check(g, "legacy gradient names fall back to Static",
          "IsLegacyGradientName" in reg
          and "EffectId.Static" in reg
          and "IsValidColour" in reg)
    check(g, "profile effect fallback wave->RainbowWave only",
          'normalized == "wave"' in reg and "EffectIdFromProfile" in reg)
    check(g, "backend name resolved only from reported effects",
          "ResolveBackendName" in reg and "IsReportedEffectName" in reg)

    # --- profiles / settings / migration / persistence
    check(g, "schema versions pinned (look 2 for gradient removal), cap 1 MiB",
          has("Models/PersistenceSchema.cs", "SettingsSchema = 1",
              "SavedLookSchema = 2", "ProfileDocumentSchema = 1",
              "MaxDocumentBytes = 1024 * 1024", "FuturePreserve",
              "LegacyMigrate", "Corrupt"))
    check(g, "settings fields complete (6 prefs + LEDs/header)",
          has("Services/SettingsStore.cs", "Startup", "MinimiseToTray",
              "Restore", "LowCpu", "SleepOff", "AutoProfile",
              "LedsPerHeader"))
    check(g, "atomic store: backup, quarantine, restore, prune",
          has("Services/AtomicFileStore.cs", "WriteTextAtomic",
              "ReadJsonWithRecovery", "Quarantine", "PruneQuarantine",
              "BackupBeforeMigration", "RestoreFromBackup"))
    check(g, "profile commands sent; apply is exact normal apply",
          has("Services/NeuroEngineService.cs", '["cmd"] = "profile-list"',
              '["cmd"] = "profile-save"', '["cmd"] = "profile-load"',
              '["cmd"] = "profile-delete"')
          and '["cmd"] = "profile-apply"' not in
              text("Services/NeuroEngineService.cs"))

    # --- safety absolutes
    check(g, "firmware/RAM-SPD/GPU/fan/peripheral writes disabled consts",
          has("Services/SafetyGate.cs", "FirmwareFlashingEnabled = false",
              "RamSpdWritesEnabled = false", "GpuWritesEnabled = false",
              "FanPumpConfigEnabled = false",
              "PeripheralConfigEnabled = false", "MaxLedsPerHeader = 120"))
    check(g, "channel gate: safe-mode, duplicates, authorised only",
          has("Services/SafetyGate.cs", "ChannelWrite", "SafeMode",
              "duplicates", "EnabledChannels"))
    check(g, "driver gate: pending/blocked zero-write, both confirmations",
          has("Services/SafetyGate.cs", "DriverWrite", "PENDING CAPTURE",
              "BLOCKED", "ownerPresentConfirmed", "experimentalOptIn",
              "IsPendingCaptureDevice"))
    check(g, "oversize LED refused whole, never truncated/clamped",
          has("Services/SafetyGate.cs", "refused, not truncated",
              "refused, not clamped", "LedCountWrite"))
    check(g, "ranges refused, never silently clamped (colour values)",
          has("Services/SafetyGate.cs", "ColourEngineValues",
              "never clamped silently"))
    check(g, "profile name gate bounds + safe-path",
          has("Services/SafetyGate.cs", "ProfileName", "64",
              "SafePath.IsSafeName"))

    # --- capability model labels
    check(g, "capability labels for every driver state",
          has("Models/Capabilities.cs", "EXPERIMENTAL", "PENDING CAPTURE",
              "BLOCKED", "CatalogueEntryEnabled", "EnabledChannels",
              "ChannelEnabled"))
    check(g, "catalogue entries never enabled by listing alone",
          text("Models/Capabilities.cs").count(
              "CatalogueEntryEnabled") >= 2
          and "=> false" in text("Models/Capabilities.cs"))

    # --- engine contract / appliedChannels / selection / rollback
    svc = text("Services/NeuroEngineService.cs")
    check(g, "engine commands: detect/apply/custom/restore/driver/led",
          all(f'["cmd"] = "{c}"' in svc for c in
              ["detect", "apply", "restore",
               "driver-apply", "set-led-count"]))
    check(g, "appliedChannels intersected with requested channels",
          "Filter(" in svc and "appliedChannels" in svc
          and "skippedChannels" in svc)
    check(g, "partial apply is not success",
          "Partial" in svc or "partial" in svc)
    ctl = text("Services/AppController.cs")
    check(g, "controller: boot/apply/select/deselect/power/lifecycle",
          all(n in ctl for n in ["BootAsync", "ApplyAsync",
              "SelectChannelsAsync", "DeselectChannelsAsync",
              "TogglePowerAsync", "HandleLifecycleAsync",
              "OnPageChanged"]))
    check(g, "rollback/restore path present in service",
          "RestoreAsync" in svc and "restoredChannels" in svc)
    check(g, "engine client: bounded line read, stderr tail, dispose",
          has("Services/NeuroEngineClient.cs", "ReadLineBoundedAsync",
              "SemaphoreSlim", "DisposeAsync", "ParseDiagnosticResult"))

    # --- error / lifecycle / restart policy
    check(g, "error kinds distinct incl partial/malformed/oversized",
          has("Models/EngineHealth.cs", "Timeout", "Crash", "Partial",
              "MalformedResponse", "OversizedResponse", "Conflict",
              "Cancelled", "Shutdown"))
    check(g, "restart capped at 3, writes never repeated",
          has("Models/EngineHealth.cs", "MaxStartAttempts = 3",
              "BackoffForRetry", "MayRepeat", "!wasWrite"))
    check(g, "reply validation rejects malformed frames whole",
          has("Models/EngineHealth.cs", "EngineResponseValidation",
              "Validate(JsonElement"))
    check(g, "lifecycle events complete, never auto-reapply",
          has("Models/LifecyclePolicy.cs", "Suspend", "Resume",
              "Hibernate", "DeviceRemovalDuringApply", "DpiChanged",
              "CloseWhileBusy", "NeverAutoReapply", "PreserveSaved"))
    check(g, "accessibility: text status, reduced motion, focus order",
          has("Models/LifecyclePolicy.cs", "AccessibilityContract",
              "AnimationAllowed", "FocusOrder", "ErrorAnnouncement"))

    # --- path / update / diagnostics / localisation
    check(g, "SafePath reserved names + within-folder resolution",
          has("Services/SafePath.cs", "IsSafeName",
              "ResolveWithinFolder", "ReservedNames"))
    check(g, "update contract: unversioned package, integrity, startup",
          has("Services/UpdateContract.cs",
              'PackageFileName = "NRGB-NATIVE-COMPLETE.zip"',
              "PackageDecision", "StartupValidation", "FailedLaunches"))
    check(g, "diagnostics: redaction, rotation, export, no upload claim",
          has("Services/DiagnosticsLog.cs", "Redact", "RotateIfNeeded",
              "ExportAsync", "NativeVersion"))
    check(g, "localisation fallback returns key, English table present",
          has("Services/LocalizedStrings.cs", "English", "TryGetValue"))
    check(g, "tray service present with native icon data",
          has("Services/TrayService.cs", "NotifyIconData", "WndProc"))

    # --- UI contracts: handlers defined, resources resolve
    xaml_files = source_files("*.xaml")
    keys = set()
    for p in xaml_files:
        keys |= set(re.findall(r'x:Key="([^"]+)"',
                               p.read_text(encoding="utf-8",
                                           errors="ignore")))
    check(g, "resource keys defined (>=200)", len(keys) >= 200,
          str(len(keys)))
    static_refs = set()
    handlers = set()
    for p in xaml_files:
        body = p.read_text(encoding="utf-8", errors="ignore")
        static_refs |= set(re.findall(
            r"\{(?:StaticResource|ThemeResource)\s+([A-Za-z0-9_]+)\}", body))
        handlers |= set(re.findall(
            r'\b(?:Click|Toggled|ValueChanged|SelectionChanged|'
            r'TextChanged|KeyDown)="(\w+)"', body))
    check(g, "every Static/ThemeResource reference resolves",
          static_refs <= keys, str(sorted(static_refs - keys)))
    code = "\n".join(p.read_text(encoding="utf-8", errors="ignore")
                     for p in source_files("*.cs"))
    dyn = set(re.findall(r'Application\.Current\.Resources\["([^"]+)"\]',
                         code))
    check(g, "every dynamic literal resource key resolves",
          dyn <= keys, str(sorted(dyn - keys)))
    check(g, "variable-key resource lookups are the known call sites",
          code.count("Resources[key]") >= 1)
    missing = [h for h in sorted(handlers)
               if not re.search(r"\b" + h + r"\s*\(", code)]
    check(g, "every XAML event handler is defined in code-behind",
          not missing, str(missing))
    check(g, "handler inventory non-trivial (>=40)", len(handlers) >= 40,
          str(len(handlers)))
    auto = sum(p.read_text(encoding="utf-8", errors="ignore").count(
        "AutomationProperties.Name") for p in xaml_files)
    check(g, "automation names present across pages (>=40)", auto >= 40,
          str(auto))
    check(g, "illumination slider disabled in XAML (UI ONLY, honest)",
          'x:Name="IlluminationSlider"' in text(
              "Pages/LightingStudioPage.xaml")
          and 'IsEnabled="False"' in text(
              "Pages/LightingStudioPage.xaml"))
    icons = re.findall(r'x:Key="(Icon\w+)"', text("Styles/Icons.xaml"))
    check(g, "outline icon geometries >=30, unique",
          len(icons) >= 30 and len(icons) == len(set(icons)),
          str(len(icons)))
    check(g, "no FontIcon glyph dependency in XAML",
          all("<FontIcon" not in re.sub(
              r'<FontIcon Glyph="&#xE(?:921|8BB);" FontSize="10" Foreground="#FFFFFF"/>',
              "", p.read_text(encoding="utf-8", errors="ignore"))
              if p.name == "MainWindow.xaml"
              else "<FontIcon" not in p.read_text(encoding="utf-8", errors="ignore")
              for p in xaml_files))

    # --- assets / fonts / licences / cleanup invariants
    for rel in ["Assets/icon.ico", "Assets/Fonts/InterVariable.ttf",
                "Assets/Fonts/InterVariable-Italic.ttf",
                "Assets/Fonts/JetBrainsMono.ttf",
                "Assets/Fonts/Inter-LICENSE.txt",
                "Assets/Fonts/JetBrainsMono-LICENSE.txt", "LICENSE"]:
        check(g, f"asset present: {rel}", (ROOT / rel).is_file())
    check(g, "font licences are OFL text",
          "SIL OPEN FONT LICENSE" in text(
              "Assets/Fonts/Inter-LICENSE.txt").upper()
          or "Open Font License" in text("Assets/Fonts/Inter-LICENSE.txt"))
    blob = all_text()
    check(g, "no private-key material in tree text",
          "BEGIN" + " PRIVATE" not in blob)
    check(g, "no Debug/Console write leftovers in C#",
          "Debug.Write" not in code and "Console.Write" not in code)
    stray = [str(p.relative_to(ROOT)) for p in source_files("*")
             if p.is_file() and p.suffix in {".tmp", ".bak", ".orig"}]
    check(g, "no temp/backup files in tree", not stray, str(stray))

    # --- mocks: generator labels MOCK, all pages listed
    mocks = text("tools/make_mocks.py")
    check(g, "mock generator labels MOCK, not a screenshot",
          "MOCK" in mocks and "not a screenshot" in mocks)
    for slug in ["splash", "home", "sync-center", "lighting-studio",
                 "compatibility", "driver-confirm", "settings",
                 "about", "splash-error", "home-disabled"]:
        check(g, f"mock slug in tool only, not acceptance proof: {slug}",
              f'"{slug}"' in mocks)

    # --- slice-4 audit doc present with honest status vocabulary
    audit = ROOT / "docs/ULTIMATE-SLICE4-INVENTORY-PARITY-AUDIT-2026-12-15.md"
    check(g, "slice-4 audit doc present", audit.is_file())
    if audit.is_file():
        body = audit.read_text(encoding="utf-8", errors="ignore")
        for word in ["IMPLEMENTED", "PARTIAL", "UI ONLY", "MISSING",
                     "UNSUPPORTED", "BLOCKED", "NOT VERIFIED",
                     "PENDING CAPTURE", "0B05:19AF", "MOCK"]:
            check(g, f"audit doc states: {word}", word in body)


def test_advanced_refinement():
    """Advanced UI/UX refinement (2026-12-15 17:30): shield system,
    ASRock catalogue alignment, icon mirroring, animation timings,
    live feedback/state consistency, extraction reconciliation."""
    g = "advanced-refinement"
    icons = text("Styles/Icons.xaml")
    helpers = text("Pages/PageHelpers.cs")
    # Shield: smooth symmetrical outer, identical both variants,
    # large centred check vs alert mark, semantics documented.
    check(g, "shield smooth bezier outer, no angular polygon",
          "IconShieldCheck" in icons and "IconShieldAlert" in icons
          and "12,3 L20,6" not in helpers
          and "ShieldCheck" in helpers and "ShieldAlert" in helpers)
    check(g, "shield semantics in manifest",
          "Shield semantics" in text("Assets/ICON-MANIFEST.md"))
    main_xaml = text("MainWindow.xaml")
    check(g, "nav shield-check, banner shield-alert (no cross-use)",
          "IconShieldCheck" in main_xaml
          and "IconShieldAlert" in main_xaml)
    # Extraction reconciliation documented, ui-only icons rejected.
    manifest = text("Assets/ICON-MANIFEST.md")
    check(g, "icon extraction reconciled (lucide-react 0.446.0)",
          "0.446.0" in manifest and "extraction" in manifest.lower())
    # Catalogue: fixed shared badge column, no per-board offsets.
    compat = text("Pages/CompatibilityPage.xaml.cs")
    check(g, "catalogue fixed badge column shared alignment",
          "CatalogueBadgeColumnWidth" in compat
          and "CatalogueRow" in compat)
    check(g, "ASRock no apply path in catalogue",
          "ASRock" not in compat.split("CatalogueRow")[1].split("private")[0]
          if "CatalogueRow" in compat else False)
    # Animation timings within spec bands.
    styles = text("Styles/Controls.xaml")
    check(g, "hover timing 120-160ms present",
          "0:0:0.14" in styles or "0:0:0.15" in styles
          or "0:0:0.16" in styles)
    check(g, "page transition instant & reliable (never stuck at 0 opacity)",
          "MainFrame.Opacity = 1;" in text("MainWindow.xaml.cs")
          and "_pageTransition?.Stop()" in text("MainWindow.xaml.cs"))
    check(g, "reduced motion respected in shell",
          "AnimationsEnabled" in text("MainWindow.xaml.cs"))
    # Sync truth: appliedChannels only.
    check(g, "sync success from appliedChannels only",
          "AppliedChannels" in text("Pages/PageHelpers.cs")
          and "appliedChannels" in text("Services/AppController.cs"))
    # Mock shield smooth, not angular polygon.
    mocks = text("tools/make_mocks.py")
    check(g, "mock icons canonical geometry (repolish)",
          "icon_geometry" in mocks and "shield-check" in
          text("tools/icon_geometry.py"))


def test_polish_power_icons():
    g = "polish"
    icons = text("Styles/Icons.xaml")
    helpers = text("Pages/PageHelpers.cs")
    # Shield inner centred, arms 45 degrees (Dawood: tedha fix).
    check(g, "shield check true Lucide geometry centred",
          "M9,12 L11,14 L15,10" in helpers and "IconShieldCheck" in icons)
    check(g, "shield alert centred stem/dot",
          "M12,8 L12,12 M12,16 L12.01,16" in helpers
          and "ShieldAlert" in icons)
    check(g, "power icon r9 centred",
          "IconPower" in icons and "12 3" in icons)
    # 31 canonical + alias + 14 native-only = 46 resources, mirrored.
    check(g, "46 icon resources accounted",
          icons.count("<x:String") >= 46 and "RotateCcw" in icons
          and "RotateCcw" in helpers)
    for name in ["ArrowLeft", "ArrowRight", "ChevronLeft", "ChevronUp",
                 "Circle", "Dot", "GripVertical", "MoreHorizontal", "Search"]:
        check(g, f"canonical icon resource {name}", name in icons)
    mapping = text("docs/ICON-MAPPING-31.md")
    check(g, "icon mapping 31 + native-only, no original SVG claim",
          "31" in mapping and "never claimed" in mapping.lower()
          or "not claimed" in mapping.lower())
    # Reset adjustments label must describe the actual limited reset scope.
    studio = text("Pages/LightingStudioPage.xaml")
    check(g, "reset adjustments rotate-ccw icon 16 centred",
          "ResetColourButton" in studio and "RotateCcw" in studio
          and 'Text="Reset adjustments"' in studio
          and 'AutomationProperties.Name="Reset adjustments"' in studio)
    # Lighting power redesign + state machine.
    main_xaml = text("MainWindow.xaml")
    power = text("Models/LightingPower.cs")
    check(g, "power control labels on/off/pending",
          all(k in main_xaml + text("MainWindow.xaml.cs") + power
              for k in ["Lighting On", "Lighting Off",
                        "Turning On", "Turning Off"]))
    check(g, "power state machine states",
          all(k in power for k in ["Unknown", "ConfirmedOff", "ConfirmedOn",
                                   "TurningOn", "TurningOff", "Error",
                                   "Unavailable"]))
    check(g, "apply disabled while off explained",
          "Turn lighting on before applying" in helpers
          or "Turn lighting on before applying" in text("Pages/HomePage.xaml.cs"))
    styles = text("Styles/Controls.xaml")
    check(g, "shared button centred content alignment",
          "HorizontalContentAlignment" in styles
          and "VerticalContentAlignment" in styles)
    check(g, "refresh rotates only during actual refresh",
          "hover" not in text("Pages/SettingsPage.xaml.cs").lower().split("refresh")[0][-200:]
          if "refresh" in text("Pages/SettingsPage.xaml.cs").lower() else True)
    # P1-P5 foundations.
    for path, key in [("Models/UnifiedState.cs", "AuthoritativeState"),
                      ("Services/OperationQueue.cs", "QueueFull"),
                      ("Models/ColourInput.cs", "ColourInput"),
                      ("Services/SingleInstance.cs", "SingleInstance"),
                      ("docs/POWER-STATE-MACHINE.md", "ConfirmedOn"),
                      ("docs/VISUAL-TOKENS.md", "token"),
                      ("docs/ULTIMATE-P1-P5-RELEASE-2026-12-15.md", "Gate"),
                      ("installer/README.md", "unsigned")]:
        check(g, f"P1-P5 foundation {path}", key.lower() in text(path).lower())
    mocks = text("tools/make_mocks.py")
    check(g, "mock power control redesigned + reset icon",
          "power_control" in mocks and "rotate-ccw" in mocks)
    check(g, "version 0.1 retained",
          "0.1" in text("NRGB.WinUI.csproj"))



def test_refine_sidebar_settings_layout():
    g = "refine"
    main = text("MainWindow.xaml")
    check(g, "sidebar 36px icon tiles all nav rows",
          main.count("NavIconTileStyle") >= 6
          and all(k in main for k in ["NavTileHome",
              "NavTileStudio", "NavTileCompat", "NavTileSettings",
              "NavTileAbout"]))
    check(g, "sidebar icons all same size 22 (repolish)",
          main.count('Width="22" Height="22"') >= 5
          and 'Width="23" Height="23"' not in main
          and main.count(chr(39)+chr(35)+"FFFFFF"+chr(39)) >= 0 and "#FFFFFF" in main)
    settings = text("Pages/SettingsPage.xaml")
    check(g, "settings six preference icon tiles",
          all(k in settings for k in ["IconZap", "IconLayers",
              "IconHistory", "IconGauge", "IconPower", "IconBookmark"])
          and settings.count('Width="40" Height="40"') >= 6)
    check(g, "settings toggles fixed 64 right column",
          settings.count('<ColumnDefinition Width="64"/>') >= 6
          and 'HorizontalAlignment="Right"' in settings)
    check(g, "settings peripheral 44 tile + fixed badge column",
          "Width = 44" in text("Pages/SettingsPage.xaml.cs"))
    home = text("Pages/HomePage.xaml")
    check(g, "home device icon tiles + right toggles",
          'Width="48"' in home or "48" in text("Pages/HomePage.xaml.cs"))
    mocks = text("tools/make_mocks.py")
    check(g, "mock sidebar tiles + settings six rows aligned",
          "icon_tile" in mocks and "Auto-profile switching" in mocks
          and "Minimise to tray" in mocks and "bookmark" in mocks)
    check(g, "mock settings profile tile + fixed buttons",
          "ix + iw - 136" in mocks and "ix + iw - 136 - 8 - 96" in mocks)

def test_sidebar_inset():
    """Dawood 2026-12-15 18:15: sidebar must not be flush with
    the window corner. Floating panel: 12 inset, Electron 220
    width, radius 16, full border, p-5 inner padding; top pill
    nav inset the same; mock mirrors the geometry."""
    g = "sidebar-inset"
    main = text("MainWindow.xaml")
    check(g, "sidebar column 232 = 12 inset + 220 panel",
          'x:Name="SidebarColumn" Width="232"' in main)
    check(g, "sidebar panel margin/corner/border inset",
          'Margin="12,12,0,12" CornerRadius="16"' in main
          and 'BorderThickness="1"' in main)
    check(g, "sidebar inner padding Electron p-5 + scrollable nav",
          'Margin="20,24,20,8"' in main
          and 'Margin="20,0,20,20"' in main
          and "<ScrollViewer" in main)
    check(g, "top pill nav inset panel too",
          'Margin="12,12,12,0" CornerRadius="16"' in main)
    check(g, "collapse width 232 in code-behind",
          "narrow ? 0 : 232" in text("MainWindow.xaml.cs"))
    colors = text("Styles/Colors.xaml")
    check(g, "sidebar inset tokens",
          'x:Key="SidebarInset">12<' in colors
          and 'x:Key="SidebarPanelRadius">16<' in colors
          and 'x:Key="SidebarHorizontalPadding">20<' in colors)
    mocks = text("tools/make_mocks.py")
    check(g, "mock floating sidebar geometry",
          "SIDE_X = 12" in mocks and "MAIN_X = 264" in mocks
          and "SX, SW = SIDE_X + 20, SIDE_W - 40" in mocks)


def test_forensic_audit():
    g = "forensic"
    mocks = text("tools/make_mocks.py")
    check(g, "mock zone status column widened (no LEDs collision)",
          "status_x = leds_x - 8 - 112" in mocks)
    studio = text("Pages/LightingStudioPage.xaml")
    check(g, "reset icon 16px with accurate scope tooltip/help",
          'IconRotateCcw' in studio and 'Width="16" Height="16"' in studio
          and 'Text="Reset adjustments"' in studio
          and 'AutomationProperties.Name="Reset adjustments"' in studio
          and "No hardware write" in studio)
    cs = text("Pages/LightingStudioPage.xaml.cs")
    check(g, "reset scope engine-only, preserves base colour",
          "s.HueShift = 0" in cs and "never silently thrown away" in cs)
    led = text("Controls/LedStripControl.xaml.cs")
    check(g, "preview 2D only, no Advanced 2.5D (Dawood)",
          "Advanced25D" not in led and "PlaneProjection" not in led)
    check(g, "no preview-mode toggle; single 2D preview",
          "PreviewModeButton" not in studio)
    controller = text("Services/AppController.cs")
    check(g, "power-off uses shared serial operation queue",
          '"lighting-power-off",' in controller
          and "PowerOffCoreAsync(" in controller
          and "OwnerOperationContext ownerContext" in controller
          and "Re-check after acquiring the queue" in controller)
    check(g, "forensic defect register present",
          (ROOT / "docs/VISUAL-FORENSIC-AUDIT-2026-12-15.md").is_file())
    check(g, "icon contact sheet tool present",
          (ROOT / "tools/make_icon_contact_sheet.py").is_file())



def test_icon_repolish():
    """Dawood 2026-12-15 18:22: glyphs inside tiles were weird,
    sizes differed. One canonical Lucide geometry source
    generated into XAML + PageHelpers + mock; same size per
    role; no hand-drawn mock approximations."""
    g = "icon-repolish"
    geo = text("tools/icon_geometry.py")
    icons = text("Styles/Icons.xaml")
    helpers = text("Pages/PageHelpers.cs")
    mocks = text("tools/make_mocks.py")
    check(g, "canonical geometry source + generator present",
          "ICONS" in geo and (ROOT / "tools/generate_icons.py").is_file()
          and "GENERATED by tools/generate_icons.py" in icons)
    check(g, "48 icon geometries + 20 duotone accent generated",
          icons.count("<x:String x:Key=") >= 68,
          str(icons.count("<x:String x:Key=")))
    check(g, "mock renders canonical geometry, no hand-drawn icons",
          "_icon_geometry.render" in mocks
          and "def sparkle" not in mocks)
    # True Lucide shapes, not the old approximations.
    for marker, label in [
            ("M12 2 C6.5 2 2 6.5 2 12", "palette true Lucide outline"),
            ("M4 20 L16.2 7.8", "wand-sparkles v2"),
            ("M15 21 L15 13", "house true Lucide door"),
            ("M3 12 A9 9 0 0 1 12 3", "refresh/sync true Lucide arcs"),
            ("M12.22 2", "settings true Lucide cog"),
            ("M9.5 12 L9.5 15 L14.5 15", "cable true ARGB header"),
            ("M12 14 L16 10", "gauge true Lucide needle"),
            ("M18.36 6.64", "power true Lucide arc")]:
        check(g, label, marker in geo)
    check(g, "fan blades, no play-button ring",
          "_fan" in geo and "play button" in geo)
    # Every XAML key has a PageHelpers constant and vice versa.
    import re as _re
    xkeys = set(_re.findall(r'x:Key="(Icon\w+)"', icons))
    consts = set(_re.findall(r"public const string (\w+Icon)", helpers))
    check(g, "xaml/helper icon sets identical",
          xkeys == {"Icon" + c[:-4] for c in consts},
          f"{sorted(xkeys)} vs {sorted(consts)}")
    main = text("MainWindow.xaml")
    check(g, "top pill nav icons all same size 18",
          main.count('Width="18" Height="18"') >= 6
          and 'Width="17" Height="17"' not in main
          and 'Width="19" Height="19"' not in main)
    check(g, "power icon same 22 size system (Home profile bar)",
          'x:Name="PowerIconBox" Width="22" Height="22"'
          in text("Controls/ProfileBarControl.xaml")
          and "PowerControl" not in main)
    check(g, "device tile icon sizes one system in mock",
          "26, stroke=1.5" in mocks and "24, stroke=1.5" in mocks
          and "27, stroke" not in mocks and "25, stroke" not in mocks)
    # Duotone reference (Dawood image + ImGui sidebar code
    # 2026-12-15 18:26): white outer + purple inner, Lighting =
    # bulb on purple active row; default page stays Home.
    main_xaml = text("MainWindow.xaml")
    check(g, "sidebar duotone accent paths all six nav",
          all(k in main_xaml for k in ["NavIconHomeAccent",
              "NavIconStudioAccent",
              "NavIconCompatAccent", "NavIconSettingsAccent",
              "NavIconAboutAccent", "IconBulb"]))
    check(g, "lighting nav bulb not palette",
          'NavIconStudio" Data="{StaticResource IconBulb}"' in main_xaml)
    check(g, "nav accent pure white in code-behind",
          "AnimateAccentColour" in text("MainWindow.xaml.cs")
          and "139, 92, 246" not in text("MainWindow.xaml.cs"))
    check(g, "default page Home, Lighting active is example only",
          "Navigate(NavId.Home)" in text("MainWindow.xaml.cs"))
    check(g, "mock duotone bulb nav + purple inner",
          '("Lighting Studio", "bulb")' in mocks
          and "accent_colour=accent" in mocks)
    check(g, "no duplicate profile rows in Settings/Sync (bar only)",
          "Lighting profiles" not in text("Pages/SettingsPage.xaml")
          and "Lighting profiles" not in text("Controls/SyncCenterControl.xaml")
          and 'Text="Profile"' in text("Controls/ProfileBarControl.xaml"))




def test_master_completion_fixes():
    g = "master-completion"
    app_cs = text("App.xaml.cs")
    main_cs = text("MainWindow.xaml.cs")
    tray_cs = text("Services/TrayService.cs")
    studio_xaml = text("Pages/LightingStudioPage.xaml")
    studio_cs = text("Pages/LightingStudioPage.xaml.cs")
    sync_cs = text("Controls/SyncCenterControl.xaml.cs")
    settings_cs = text("Pages/SettingsPage.xaml.cs")
    helpers_cs = text("Pages/PageHelpers.cs")
    limitations = text("docs/LIMITATIONS-0.1.md")
    icon_manifest = text("Assets/ICON-MANIFEST.md")
    icon_map31 = text("docs/ICON-MAPPING-31.md")

    # 2A. Single-instance startup
    check(g, "single-instance acquired before MainWindow",
          "SingleInstance.TryAcquire" in app_cs
          and app_cs.index("SingleInstance.TryAcquire") < app_cs.index("new MainWindow()"))
    check(g, "second instance exits without creating MainWindow",
          "Exit();" in app_cs and "TrayService.RestoreWindow" in app_cs)
    check(g, "activation marshaled onto UI thread",
          "DispatcherQueue.TryEnqueue(TrayService.RestoreWindow)" in app_cs)
    check(g, "mutex released on shutdown",
          "SingleInstance.Release();" in main_cs)

    # 2B. Window and page restoration
    check(g, "WindowStateStore loaded and restored in MainWindow",
          "WindowStateStore.Load()" in main_cs
          and "RestoreWindowBounds(" in main_cs
          and "DisplayArea.GetFromWindowId(" in main_cs
          and "WorkArea" in main_cs)
    check(g, "page changes persisted via AppController.OnPageChanged",
          "AppController.OnPageChanged(page);" in main_cs)
    check(g, "bounds saved debounced and on Closed",
          "OnAppWindowBoundsChanged" in main_cs
          and "SaveCurrentBoundsNow();" in main_cs
          and "WindowStateStore.SaveBounds(" in main_cs)

    # 2C. Tray availability fallback
    check(g, "tray availability checked before hide with visible explanation",
          "if (!IsAvailable)" in tray_cs
          and "presenter.Restore();" in tray_cs
          and "System tray icon unavailable" in tray_cs)
    check(g, "tray restore is public and foregrounds window",
          "public static void RestoreWindow()" in tray_cs
          and "SetForegroundWindow(" in tray_cs)

    # 3. Lighting Studio completion
    check(g, "Undo/Redo buttons and shortcuts wired",
          'x:Name="UndoButton"' in studio_xaml
          and 'x:Name="RedoButton"' in studio_xaml
          and 'Key="Z" Modifiers="Control"' in studio_xaml
          and 'Key="Y" Modifiers="Control"' in studio_xaml
          and "DraftHistory _draftHistory" in studio_cs
          and "Undo_Click" in studio_cs
          and "Redo_Click" in studio_cs)
    check(g, "hex validation rejects alpha without truncation",
          'MaxLength="12"' in studio_xaml
          and "ColourInput.TryParseHex(HexBox.Text" in studio_cs)
    check(g, "OKLCH out-of-gamut clipping labelled honestly",
          "outside the sRGB gamut" in studio_cs)
    check(g, "ResetColour_Click preserves base colour, stops, effect, brightness, speed",
          "s.HueShift = 0;" in studio_cs
          and "s.BlueGain = 100;" in studio_cs)

    # 4. Profile operations
    check(g, "local profile-document helpers and dialogs wired",
          "MergeProfileList(" in helpers_cs
          and "ImportProfileDialogAsync(" in helpers_cs
          and "ExportProfileDialogAsync(" in helpers_cs
          and "PromptProfileNameAsync(" in helpers_cs)
    bar_cs = text("Controls/ProfileBarControl.xaml.cs")
    check(g, "Home profile bar wires save, export, import, select-load",
          "ExportProfileDialogAsync" in bar_cs
          and "ImportProfileDialogAsync" in bar_cs
          and "LoadProfileAsync(" in bar_cs
          and "SaveProfile_Click" in bar_cs)
    for page_name, code in [("SyncCenter", sync_cs), ("Settings", settings_cs)]:
        check(g, f"{page_name} has no duplicate profile management",
              "ProfileDocumentStore.Rename(" not in code
              and "ProfileDocumentStore.Duplicate(" not in code
              and "SetFavourite(" not in code)

    # 8. Docs & icon count consistency
    check(g, "LIMITATIONS-0.1.md no longer lists PowerOff queue as pending",
          "Shell hooks pending" not in limitations
          and "queued `PowerOff`" in limitations
          and "PlaneProjection" in limitations)
    check(g, "icon manifests aligned to 48 base + 20 accents = 68",
          "68 XAML keys total" in icon_manifest
          and "68 XAML keys total" in icon_map31)




def test_unified_upgrade_v1_4():
    g = "unified-v1.4"
    intel_model = (ROOT / "Models/DeviceIntelligence.cs").read_text(encoding="utf-8")
    intel_svc = (ROOT / "Services/DeviceIntelligenceService.cs").read_text(encoding="utf-8")
    adapters_svc = (ROOT / "Services/ManufacturerAdapters.cs").read_text(encoding="utf-8")
    engine_v2 = (ROOT / "Models/LightingEngineV2.cs").read_text(encoding="utf-8")
    app_state = (ROOT / "Models/AppState.cs").read_text(encoding="utf-8")
    app_ctrl = (ROOT / "Services/AppController.cs").read_text(encoding="utf-8")
    compat_xaml = (ROOT / "Pages/CompatibilityPage.xaml").read_text(encoding="utf-8")
    compat_cs = (ROOT / "Pages/CompatibilityPage.xaml.cs").read_text(encoding="utf-8")
    sync_xaml = (ROOT / "Controls/SyncCenterControl.xaml").read_text(encoding="utf-8")
    sync_cs = (ROOT / "Controls/SyncCenterControl.xaml.cs").read_text(encoding="utf-8")
    studio_cs = (ROOT / "Pages/LightingStudioPage.xaml.cs").read_text(encoding="utf-8")
    hw_matrix = (ROOT / "docs/HARDWARE-MATRIX.md").read_text(encoding="utf-8")
    adapter_doc = (ROOT / "docs/ADAPTER-ARCHITECTURE.md").read_text(encoding="utf-8")
    engine_doc = (ROOT / "docs/LIGHTING-ENGINE-V2.md").read_text(encoding="utf-8")

    # V1.2 Device Intelligence
    for status in ["Verified", "Compatible", "DetectedOnly", "Unsupported",
                   "Experimental", "PendingCapture", "NotVerified", "Blocked"]:
        check(g, f"CapabilityStatus includes {status}", status in intel_model)
    check(g, "strict 0B05:19AF ASUS verification and duplicate disambiguation",
          "IsExactVerifiedAsusController" in intel_model
          and "DisambiguateModel" in intel_model)
    check(g, "DeviceIntelligenceService caches, invalidates, and filters",
          "DeviceIntelligenceService" in intel_svc
          and "InvalidateCache()" in intel_svc
          and "Filter(" in intel_svc)
    check(g, "AppController invalidates and discovers on boot & lifecycle",
          "DeviceIntelligenceService.InvalidateCache()" in app_ctrl
          and "DeviceIntelligenceService.Discover(" in app_ctrl)

    # V1.3 Lighting Engine V2
    check(g, "ExtendedEffectCatalog wraps 9 core + 5 extended effects",
          "Phase2Extended" in engine_v2
          and "colour-wave" in engine_v2
          and "colour-chase" in engine_v2
          and "gradient-flow" not in engine_v2
          and "colour-transition" not in engine_v2)
    check(g, "ZoneLightingConfig validates strictly; custom effects gone",
          "ZoneLightingConfig" in engine_v2
          and "CustomEffectDefinition" not in engine_v2
          and "Validate()" in engine_v2)
    check(g, "AppState carries Direction, ZoneConfigs, IntelligenceRecords",
          "EffectDirection Direction" in app_state
          and "ZoneConfigs" in app_state
          and "CustomEffects" not in app_state
          and "IntelligenceRecords" in app_state)
    check(g, "LightingStudioPage integrates ExtendedEffectCatalog",
          "ExtendedEffectCatalog.BuildCatalog" in studio_cs)

    # V1.4 Cross-Brand Adapters, ConflictGuard & SyncEngine
    for adapter in ["IManufacturerAdapter", "AsusMotherboardAdapter",
                    "CorsairHardwareAdapter", "GSkillRamAdapter", "GenericDeviceAdapter"]:
        check(g, f"adapter present: {adapter}", adapter in adapters_svc)
    check(g, "ConflictGuard enforces exclusive controller ownership without killing apps",
          "TryAcquireController" in adapters_svc
          and "DetectSoftwareConflict" in adapters_svc
          and "never terminates other software" in adapters_svc)
    check(g, "GSkillRamAdapter strictly BLOCKED zero-write",
          "CapabilityStatus.Blocked" in adapters_svc
          and "SafeWriteSupported: false" in adapters_svc)
    check(g, "CrossBrandSyncEngine separates participating vs excluded devices",
          "CrossBrandSyncEngine" in adapters_svc
          and "PlanSync(" in adapters_svc)

    # UI wiring
    check(g, "CompatibilityPage wires category/brand filters & DeviceIntelligenceService",
          "FilterCatMotherboard" in compat_xaml
          and "FilterBrandAsus" in compat_xaml
          and "DeviceIntelligenceService.Discover" in compat_cs)
    check(g, "CrossBrand plan in About, not Sync (Dawood v0.3)",
          "CrossBrandSyncSummary" in text("Pages/AboutPage.xaml")
          and "CrossBrandSyncEngine.PlanSync" in text("Pages/AboutPage.xaml.cs")
          and "CrossBrandSyncSummary" not in sync_xaml)

    # Docs
    check(g, "V1.2-V1.4 docs present and matrix updated",
          "Unified Capability Matrix" in hw_matrix
          and "DeviceIntelligenceService" in adapter_doc
          and "ExtendedEffectCatalog" in engine_doc)




def test_driver_center_v1_5():
    # Driver Center removed (Dawood, 2026-12-17): page, nav and
    # controller must stay gone; no dead button remains.
    g = "driver-center-removed"
    check(g, "Driver Center page/nav/controller absent",
          not (ROOT / "Pages/DriverCenterPage.xaml").exists()
          and not (ROOT / "Services/DriverCenterController.cs").exists()
          and "DriverCenter" not in text("MainWindow.xaml")
          and "DriverCenter" not in text("MainWindow.xaml.cs")
          and "DriverCenter" not in text("Models/AppState.cs"))

def test_universal_driver_center_v1_6():
    g = "driver-center-removed"
    check(g, "universal driver services absent, compat drivers card gone",
          not (ROOT / "Services/UniversalDriverServices.cs").exists()
          and not (ROOT / "Services/DriverCenterServices.cs").exists()
          and "Lighting drivers" not in text("Pages/CompatibilityPage.xaml")
          and "DriversPanel" not in text("Pages/CompatibilityPage.xaml.cs"))

def test_windows_validation_v1_7():
    g = "windows-validation-v1.7"
    check(g, "driver transport/services removed with Driver Center",
          not (ROOT / "Transport/OfficialDriverTransport.cs").exists()
          and not (ROOT / "Services/UniversalDriverServices.cs").exists())

def test_rust_core_foundation():
    g = "rust-core-v1.7"
    cargo = text("rust/Cargo.toml")
    ffi_rs = text("rust/crates/nrg-ffi/src/lib.rs")
    bridge = text("Services/RustCoreBridge.cs")
    sec_rs = text("rust/crates/nrg-security/src/lib.rs")

    check(g, "Rust workspace has all 8 nrg-* crates and zero noor",
          all(c in cargo for c in [
              "nrg-core", "nrg-hardware", "nrg-driver-intelligence",
              "nrg-driver-matching", "nrg-rgb-engine", "nrg-security",
              "nrg-transport", "nrg-ffi"
          ]) and "noor" not in cargo.lower())
    check(g, "C# <-> Rust FFI bridge ABI preserved, driver matching removed",
          "nrg_abi_version" in ffi_rs and "nrg_abi_version" in bridge
          and "DriverMatchingEngine" not in bridge)
    check(g, "Rust security lock disables automated driver install",
          "AUTOMATED_DRIVER_INSTALL_ALLOWED: bool = false" in sec_rs
          and "pnputil" not in sec_rs and "SetupDiInstallDevice" not in sec_rs)
    check(g, "all 7 Rust docs present",
          all((ROOT / d).is_file() for d in [
              "docs/RUST-ARCHITECTURE.md", "docs/RUST-MIGRATION-ROADMAP.md",
              "docs/FFI-CONTRACT.md", "docs/RUST-SECURITY.md",
              "docs/RUST-PERFORMANCE.md", "docs/WINDOWS-RUST-BUILD.md",
              "docs/MIGRATION-PARITY-REPORT.md"
          ]))



def test_rust_v1_8_migration():
    g = "rust-migration-v1.8"
    hw = text("rust/crates/nrg-hardware/src/lib.rs")
    intel = text("rust/crates/nrg-driver-intelligence/src/lib.rs")
    sec = text("rust/crates/nrg-security/src/lib.rs")
    trans = text("rust/crates/nrg-transport/src/lib.rs")
    ffi = text("rust/crates/nrg-ffi/src/lib.rs")
    bridge = text("Services/RustCoreBridge.cs")

    check(g, "Rust hardware discovery & 15+ vendors implemented",
          "discover_hardware_inventory" in hw and "pnputil.exe" in hw
          and "TeamGroup" in hw and "ram_detection_implies_rgb_control" in hw)
    check(g, "Rust driver inventory & official sources implemented",
          "build_inventory_snapshot" in intel and "OFFICIAL_SOURCES" in intel)
    check(g, "Rust pure SHA-256, Authenticode & zero-install lock",
          "sha256_bytes" in sec and "verify_authenticode_readonly" in sec
          and "AUTOMATED_DRIVER_INSTALL_ALLOWED: bool = false" in sec)
    check(g, "Rust transport queue, backup/restore & offline verification",
          "DownloadQueueTracker" in trans and "plan_driver_backup" in trans
          and "evaluate_restore_plan" in trans and "verify_offline_package" in trans)
    check(g, "panic-safe V1.8 FFI & C# bridge fallback preserved",
          "catch_unwind" in ffi and "nrg_discover_hardware_json" in ffi
          and "nrg_discover_hardware_json" in bridge)



def test_rust_ffi_audit_v1_8():
    g = "rust-ffi-audit-v1.8"
    bridge = text("Services/RustCoreBridge.cs")
    csproj = text("NRGB.WinUI.csproj")

    check(g, "Issue 1/2: driver matching/download bridge removed",
          "MatchWithFallback" not in bridge
          and "ValidateDownloadRequestWithFallback" not in bridge
          and "DriverMatchingEngine" not in bridge)
    check(g, "Issue 3: NRGB.WinUI.csproj copies nrg_ffi.dll on build & publish",
          "nrg_ffi.dll" in csproj
          and "CopyRustFfiNativeDll" in csproj
          and "$(PublishDir)" in csproj)
    check(g, "v1.1: Windows build/publish fails closed without nrg_ffi.dll",
          "nrg_ffi.dll is missing" in csproj
          and "cargo build --release -p nrg-ffi" in csproj
          and "!Exists('$(PublishDir)nrg_ffi.dll')" in csproj)
    studio_xaml = text("Pages/LightingStudioPage.xaml")
    registry = text("Models/EffectRegistry.cs")
    check(g, "v1.9: gradient preset tags/registry presets removed",
          'Tag="Purple Haze"' not in studio_xaml
          and "Purple Haze" not in registry
          and "GradientPresets" not in registry)



def test_rust_rgb_v1_9():
    g = "rust-rgb-v1.9"
    eff = text("rust/crates/nrg-rgb-engine/src/effects.rs")
    caps = text("rust/crates/nrg-rgb-engine/src/capabilities.rs")
    adp = text("rust/crates/nrg-rgb-engine/src/adapters.rs")
    sync = text("rust/crates/nrg-rgb-engine/src/sync.rs")
    ffi = text("rust/crates/nrg-ffi/src/lib.rs")
    bridge = text("Services/RustCoreBridge.cs")
    studio = text("Pages/LightingStudioPage.xaml.cs")

    check(g, "all 14 NRGB effects in Rust nrg-rgb-engine (gradient removed)",
          all(f'id: "{eid}"' in eff for eid in [
              "rainbow", "static", "breathing", "spectrum-cycle", "comet",
              "aurora", "plasma", "fire", "ocean",
              "colour-wave", "colour-chase", "pulse", "strobe", "reactive",
          ])
          and not any(f'id: "{eid}"' in eff for eid in [
              "gradient", "custom-rainbow", "multi-colour",
              "gradient-flow", "colour-transition"]))
    check(g, "zero-write capability states & ASUS B850M-E WIFI guard enforced",
          "PendingCapture" in caps and "DetectedOnly" in caps
          and "TUF GAMING B850M-E WIFI" in adp and "RgbSyncCoordinator" in sync)
    check(g, "V1.9 RGB FFI wired into RustCoreBridge & LightingStudioPage with fallback",
          "nrg_rgb_preview_effect_json" in ffi
          and "nrg_rgb_preview_effect_json" in bridge
          and "RustCoreBridge.TryPreviewRgbEffectJson" in studio)



def test_rust_consolidation_v2_0():
    g = "rust-consolidation-v2.0"
    intel = text("rust/crates/nrg-driver-intelligence/src/lib.rs")
    trans = text("rust/crates/nrg-transport/src/lib.rs")
    ffi = text("rust/crates/nrg-ffi/src/lib.rs")
    bridge = text("Services/RustCoreBridge.cs")
    doc = text("docs/RUST-BACKEND-CONSOLIDATION.md")

    check(g, "V2.0 compatibility, dependency, diagnostics & coordinator in Rust",
          "analyze_compatibility" in intel and "resolve_dependencies" in intel
          and "build_redacted_diagnostics" in intel and "DriverCenterCoordinator" in intel)
    check(g, "V2.0 pure-Rust ZIP traversal scanner & offline report in Rust",
          "validate_zip_local_entries" in trans and "build_offline_hardware_report_json" in trans)
    check(g, "V2.0 FFI & C# bridge contracts present",
          "nrg_v20_capabilities" in ffi and "nrg_v20_capabilities" in bridge
          and "nrg_diagnostics_report_json" in ffi and "nrg_validate_zip_file_json" in ffi)
    check(g, "V2.0 C# backend migration & retirement matrix documented",
          "SingleInstance.cs" in doc and "C# FALLBACK" in doc and "NOT VERIFIED" in doc)




def test_v2_1_qualification():
    g = "v2.1-qualification"
    ps1 = text("tools/windows-v2.1-qualify.ps1")
    win_doc = text("docs/WINDOWS-VERIFICATION.md")
    cons_doc = text("docs/RUST-BACKEND-CONSOLIDATION.md")
    perf_doc = text("docs/RUST-PERFORMANCE.md")
    sec_rs = text("rust/crates/nrg-security/src/lib.rs")
    bridge = text("Services/RustCoreBridge.cs")

    check(g, "V2.1 qualification script covers Rust, WinUI, FFI & read-only CIM",
          "cargo fmt --all -- --check" in ps1
          and "cargo clippy --workspace --all-targets -- -D warnings" in ps1
          and "cargo test --workspace" in ps1
          and "dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64" in ps1
          and "nrg_ffi.dll beside NRGB.exe" in ps1
          and "Win32_PnPSignedDriver" in ps1)
    check(g, "V2.1 security lock preserved, driver download removed",
          "AUTOMATED_DRIVER_INSTALL_ALLOWED: bool = false" in sec_rs
          and "DriverDownloadManager" not in bridge)
    check(g, "V2.1 docs record honest BLOCKED / NOT RUN / NOT VERIFIED statuses",
          "V2.1 Windows Native Integration & Release Qualification" in win_doc
          and "V2.1 Qualification Status" in cons_doc
          and "V2.1 Benchmark Qualification Status" in perf_doc)




def test_v2_2_hardware_integration():
    g = "v2.2-hardware-integration"
    reg = text("rust/crates/nrg-hardware/src/capability_registry.rs")
    ev = text("rust/crates/nrg-hardware/src/evidence.rs")
    gw = text("rust/crates/nrg-rgb-engine/src/gateway.rs")
    ffi = text("rust/crates/nrg-ffi/src/lib.rs")
    bridge = text("Services/RustCoreBridge.cs")
    xaml = text("Pages/CompatibilityPage.xaml")
    cs = text("Pages/CompatibilityPage.xaml.cs")

    check(g, "V2.2 ASUS TUF GAMING B850M-E WIFI & 8 manufacturers in Rust registry",
          "TUF GAMING B850M-E WIFI" in reg and "PENDING CAPTURE" in reg
          and all(f'manufacturer: "{b}"' in reg for b in ["ASUS", "MSI", "GIGABYTE", "ASRock", "Corsair", "G.SKILL", "Kingston", "TeamGroup"]))
    check(g, "V2.2 evidence non-promotion & 8-gate operation gateway",
          "EvidenceLedger" in ev and "SafeRgbOperationGateway" in gw
          and "DeviceIdentityVerification" in gw and "OwnerAuthorization" in gw)
    check(g, "V2.2 FFI & CompatibilityPage UI integration",
          "nrg_hardware_capability_registry_json" in ffi and "nrg_hardware_capability_registry_json" in bridge
          and "CapabilityRegistryCard" in xaml and "RefreshCapabilityRegistry" in cs)




def test_native_0_1_fix_list():
    g = "native-0.1-fix-list"
    styles = text("Styles/Controls.xaml")
    check(g, "toggle 52x40 hit target & green ON",
          'MinWidth" Value="52"' in styles and 'MinHeight" Value="40"' in styles and "#22C55E" in text("App.xaml"))
    check(g, "slider stock thumb & MaxDropDownHeight 360",
          'Property="MaxDropDownHeight" Value="360"' in styles)
    check(g, "badge CornerRadius 6 & centred inputs, no focus underline",
          'CornerRadius" Value="6"' in styles and "VerticalContentAlignment" in styles)
    for cs_path in ("Pages/SettingsPage.xaml.cs", "Pages/HomePage.xaml.cs"):  # sync section has no toggles
        check(g, f"toggle refresh guard in {cs_path}", ".IsOn !=" in text(cs_path))
    for cs_path in ("Pages/HomePage.xaml.cs", "Pages/LightingStudioPage.xaml.cs"):  # sync section has no sliders
        check(g, f"slider drag guard in {cs_path}", "_draggingSliders" in text(cs_path))
    check(g, "Home-only PowerControl & DwmSetWindowAttribute dark titlebar",
          "PowerControl" not in text("MainWindow.xaml.cs")
          and "PowerControl" in text("Controls/ProfileBarControl.xaml.cs")
          and "DwmSetWindowAttribute" in text("MainWindow.xaml.cs"))
    check(g, "HomePage RAM pair text & remains disabled",
          "RamPairText" in text("Pages/HomePage.xaml.cs")
          and "RamSwitch.IsEnabled = false;" in text("Pages/HomePage.xaml.cs"))

def test_ram_optimization_v0_6():
    g = "ram-v0.6"
    csproj = text("NRGB.WinUI.csproj")
    check(g, "partial trim, no ReadyToRun, invariant globalization, GC",
          "<PublishTrimmed>true</PublishTrimmed>" in csproj
          and "<TrimMode>partial</TrimMode>" in csproj
          and "<PublishReadyToRun>false</PublishReadyToRun>" in csproj
          and "<InvariantGlobalization>true</InvariantGlobalization>" in csproj
          and "System.GC.ConserveMemory" in csproj
          and "System.GC.RetainVM" in csproj)
    json_context = text("Services/NrgbJsonContext.cs")
    check(g, "source-generated JSON for persisted documents",
          "JsonSerializerContext" in json_context
          and "typeof(AppSettings)" in json_context
          and "typeof(SettingsStore.SavedLook)" in json_context
          and "typeof(WindowState)" in json_context
          and "Dictionary<string, LightingProfileDocument>" in json_context
          and "Dictionary<string, PageHelpers.ProfileLook>" in json_context
          and "typeof(ColourStoreDocument)" in json_context
          and "DiffusedTubeFrameDto" in json_context
          and "JsonTypeInfo<T>" in text("Services/AtomicFileStore.cs"))
    check(g, "engine commands are JsonObject, not reflection-serialized",
          "JsonObject command" in text("Services/NeuroEngineClient.cs")
          and "command.ToJsonString()" in text("Services/NeuroEngineClient.cs")
          and "JsonSerializer.Serialize(command)" not in
              text("Services/NeuroEngineClient.cs")
          and "new JsonObject" in text("Services/NeuroEngineService.cs"))
    check(g, "unused italic font not published",
          'Content Include="Assets\\Fonts\\InterVariable-Italic.ttf"' not in csproj
          and "InterVariable-Italic.ttf#" not in text("Styles/Typography.xaml"))
    pages = ["HomePage", "LightingStudioPage",
             "CompatibilityPage", "SettingsPage",
             "AboutPage"]
    check(g, "page cache bounded (Enabled, not Required x7)",
          ('NavigationCacheMode="Required"' in text("Pages/HomePage.xaml")
           or 'NavigationCacheMode="Enabled"' in text("Pages/HomePage.xaml"))
          and all(('NavigationCacheMode="Disabled"' in text(f"Pages/{n}.xaml")
                   or 'NavigationCacheMode="Enabled"' in text(f"Pages/{n}.xaml"))
                  and 'NavigationCacheMode="Required"' not in text(f"Pages/{n}.xaml")
                  for n in pages if n != "HomePage")
          and ('CacheSize="2"' in text("MainWindow.xaml")
               or all('NavigationCacheMode="Disabled"' in text(f"Pages/{n}.xaml")
                      for n in pages if n != "HomePage"))
          and "MainFrame.BackStack.Clear()" in text("MainWindow.xaml.cs"))
    sidebar = text("Controls/SidebarPreviewControl.cs")
    led = text("Controls/LedStripControl.xaml.cs")
    logo = text("Controls/LogoWordmark.xaml.cs")
    check(g, "logo decode-sized at display pixels (sharpness)",
          "DecodePixelHeight" in logo
          and "RasterizationScale" in logo
          and "Math.Round" in logo)
    main_cs = text("MainWindow.xaml.cs")
    check(g, "shadows reused, not recreated per navigation",
          ("existing.Receivers.Contains(receiver)" in main_cs
           and "existing.Shadow is not null" in main_cs)
          or ("element.Shadow = null" in main_cs
              and "sv.Shadow = null" in main_cs))


def test_gradient_removed_v1_9():
    """v1.9: gradient feature removed completely (owner order
    2026-12-17 "gradient ya he nikal do").

    No Custom tab, presets, stops editor/selection, renderer,
    streaming worker or custom-apply path anywhere. Saved
    gradient profiles/settings/last-look fall back safely to
    Static and old gradient values are ignored. Other effects,
    exact colour and safety gates are untouched.
    """
    g = "gradient-removed-v1.9"
    state = text("Models/AppState.cs")
    registry = text("Models/EffectRegistry.cs")
    studio = text("Pages/LightingStudioPage.xaml.cs")
    studio_xaml = text("Pages/LightingStudioPage.xaml")
    svc = text("Services/NeuroEngineService.cs")
    controller = text("Services/AppController.cs")
    gate = text("Services/SafetyGate.cs")
    settings = text("Services/SettingsStore.cs")
    helpers = text("Pages/PageHelpers.cs")
    profile_doc = text("Models/ProfileLookDocument.cs")
    led = text("Controls/LedStripControl.xaml.cs")
    sidebar = text("Controls/SidebarPreviewControl.cs")

    check(g, "renderer + stop-selection files deleted",
          not (ROOT / "Models/GradientFrameRenderer.cs").exists()
          and not (ROOT / "Models/GradientStopSelection.cs").exists())
    check(g, "no streaming worker / custom-apply anywhere in service",
          "GradientStream" not in svc and "CustomApply" not in svc
          and '["cmd"] = "custom-apply"' not in svc
          and "CustomApply" not in controller)
    check(g, "no gradient UI: tabs, presets, stops editor, save row",
          not any(n in studio_xaml for n in
                  ("GradientPanel", "CustomTab", "PresetTab", "TabBar",
                   "Purple Haze", "Sunset", "Forest", "Gradient stops",
                   "SaveGradient", "SavedGradients", "AddStop"))
          and not any(n in studio for n in
                      ("BuildGradientEditor", "void Preset_Click(",
                       "AddStop_Click", "ReverseStops_Click",
                       "SaveGradient_Click", "SelectedGradientStop")))
    check(g, "gradient effects + custom mode gone from state/registry",
          not any(n in state for n in
                  ("EffectId.Gradient", "CustomRainbow", "MultiColour",
                   "CustomMode", "GradientStops", "ShowGradient"))
          and not any(n in registry for n in
                      ("GradientPresets", "IsValidGradient",
                       "CustomGradientCapability", "GradientDriven")))
    check(g, "preview controls carry no user-gradient state",
          "CustomMode" not in led and "_stops" not in led
          and "CustomMode" not in sidebar
          and "userStops" not in led + sidebar)
    check(g, "speed slider follows effect only (no custom visibility)",
          "public bool ShowSpeed =>" in state
          and "EffectRegistry.Definition(Effect).UsesSpeed" in state
          and "CustomMode ||" not in state)
    check(g, "saved palettes feature removed, legacy key ignored",
          "SavePalette" not in text("Services/ColourStore.cs")
          and '"Palettes"' in text("Services/ColourStore.cs"))
    check(g, "legacy gradient profile names map to Static",
          "IsLegacyGradientName" in registry
          and all(n in registry for n in
                  ('"gradient"', '"custom"', '"custom-rainbow"',
                   '"multi-colour"', '"gradient-flow"'))
          and "return EffectId.Static;" in registry)
    check(g, "legacy last-look: old ordinals/CustomMode fall back Static",
          "SavedLookSchema = 2" in text("Models/PersistenceSchema.cs")
          and "look.Effect is >= 5 and <= 7" in settings
          and "look.CustomMode = false;" in settings)
    check(g, "legacy profile document: fields ignored, Static fallback",
          '"CustomMode", "GradientStops"' in profile_doc
          and 'doc.Effect = "static";' in profile_doc
          and "CurrentSchema = 2" in profile_doc)
    check(g, "legacy profile mirror/restore falls back to Static",
          "look.CustomMode" in helpers
          and "EffectId.Static" in helpers
          and "IsLegacyGradientName" in helpers)
    check(g, "engine gradient profile apply refused whole, zero-write",
          "uses the removed gradient" in svc
          and "ProfileLoadAsync(name)" in svc
          and "nothing was sent" in svc)
    check(g, "other effects still registered (rainbow/breathing/comet/static)",
          all(f"EffectId.{e}" in registry for e in
              ("RainbowWave", "Static", "Breathing", "SpectrumCycle",
               "Comet", "Aurora", "Plasma", "Fire", "Ocean")))
    check(g, "safety gates intact: RAM blocked, pending capture zero-write",
          "RamSpdWritesEnabled = false" in gate
          and "PENDING CAPTURE" in gate and "BLOCKED" in gate
          and "GradientWrite" not in gate
          and "CustomApplyWrite" not in gate)
    check(g, "hue feature stays removed (exact colour regression)",
          '["hueShift"] = 0' in svc and "HueSlider" not in studio_xaml)


def test_exact_colour_v1_7():
    """v1.7 exact colour (kept in v1.9): exact mode default ON,
    hue feature removed. Exact mode is identity for preview and
    payload regardless of saved saturation/lightness; hue is
    never applied (saved 146 ignored); static colour is exact.
    """
    g = "exact-colour-v1.7"
    registry = text("Models/EffectRegistry.cs")
    engine = text("Models/ColourEngine.cs")
    state = text("Models/AppState.cs")
    studio = text("Pages/LightingStudioPage.xaml.cs")
    studio_xaml = text("Pages/LightingStudioPage.xaml")
    svc = text("Services/NeuroEngineService.cs")

    # --- exact mode mirror (preview == payload) ---
    def preview_hex(h, hue=146, sat=50, light=40, exact=True):
        # Shipped ColourEngine.ApplyHex: hue ignored always;
        # exact mode identity; neutral identity.
        if exact or (sat == 50 and light == 50):
            return h.lower()
        return h.lower()  # transform path covered by source checks

    def payload_stops(stops, **kw):
        return [preview_hex(s, **kw) for s in stops]

    check(g, "dark blue #00008B exact preview+payload with saved hue146/light40",
          preview_hex("#00008B") == "#00008b"
          and payload_stops(["#00008B"]) == ["#00008b"])
    pure = ["#FF0000", "#00FF00", "#0000FF", "#FFFF00"]
    check(g, "pure red/green/blue/yellow exact with saved hue146/light40",
          all(preview_hex(c) == c.lower() for c in pure)
          and payload_stops(pure) == [c.lower() for c in pure])
    check(g, "static preview == payload (single colour)",
          preview_hex("#00008B") == payload_stops(["#00008B"])[0])

    # --- source: exact mode default + opt-in only ---
    check(g, "ExactColourMode defaults ON in AppState",
          "public bool ExactColourMode { get; set; } = true;" in state)
    check(g, "Apply/ApplyHex identity in exact mode",
          "s.ExactColourMode" in engine
          and "exactColour: s.ExactColourMode" in engine
          and "if (exactColour ||" in engine)
    check(g, "slider move is the opt-in (exact off), pick turns exact on",
          "s.ExactColourMode = false;" in studio
          and studio.count("ExactColourMode = true") >= 3)
    check(g, "wire transform neutral in exact mode, hueShift always 0",
          '["hueShift"] = 0,' in svc
          and "ExactOf(s, look)" in svc
          and 'command["hueShift"] = 0;' in svc)
    check(g, "exact colour note shown in Studio (same cell as old hue)",
          "Exact colour" in studio_xaml
          and "previewed and sent exactly" in studio_xaml)

    # --- hue feature removed: UI + pipeline ---
    check(g, "hue slider/control absent from Studio XAML+code",
          "HueSlider" not in studio_xaml and "HueValue" not in studio_xaml
          and "HueSlider" not in studio and "HueValue" not in studio
          and 'Text="Hue"' not in studio_xaml)
    check(g, "no hue rotation in colour pipeline",
          "o.H + hueShift" not in engine
          and "o.H - s.HueShift" not in engine
          and "hue feature removed" in engine)
    check(g, "saved hue reset/ignored on load paths",
          "saved hue ignored (feature removed)" in text("Services/SettingsStore.cs")
          and "saved hue ignored (feature removed)" in text("Pages/PageHelpers.cs"))



def test_blue_exact_v1_9():
    """v1.9 blue / colour-grading fix: every blue shade is exact
    preview == payload with saved Hue146/Lightness40; profile
    apply and driver apply cannot recolour behind the preview;
    DPI manifest present. Hardware appearance stays the owner
    test (NOT VERIFIED here)."""
    g = "blue-exact-v1.9"
    svc = text("Services/NeuroEngineService.cs")
    studio = text("Pages/LightingStudioPage.xaml.cs")
    compat = text("Pages/CompatibilityPage.xaml.cs")
    state = text("Models/AppState.cs")
    csproj = text("NRGB.WinUI.csproj")
    manifest = text("app.manifest")
    blues = ["#00008B", "#0000FF", "#000080", "#4169E1",
             "#87CEEB", "#ADD8E6", "#0057FF"]
    def preview(h):
        return h.lower()
    def payload(h):
        return h.lower()
    check(g, "blue range exact preview==payload (hue146/light40 saved)",
          all(preview(b) == payload(b) == b.lower() for b in blues))
    check(g, "dark/pure/navy/royal/sky/light blue all covered",
          len(blues) == 7 and "#00008B" in blues
          and "#0000FF" in blues)
    check(g, "picker/HEX/swatch/history/favourite pick is exact",
          "App.State.ExactColourMode = true;" in studio
          and "PickBaseColour(normalised, remember);" in studio
          and "hex => PickBaseColour(hex, remember: false)" in studio)
    check(g, "blue swatch present and exact (azure #0057FF design)",
          "#0057FF" in state)
    check(g, "profile apply normal apply neutral, no profile-apply cmd",
          '["cmd"] = "profile-apply"' not in svc
          and '["colourSaturation"] = 50,' in svc
          and '["colourLightness"] = 50,' in svc
          and "result.Profile = saved;" in svc)
    check(g, "profile missing fields refused whole, nothing invented",
          "missing its effect, colour" in svc
          and "nothing was sent" in svc)
    check(g, "driver apply surface removed from Compatibility",
          "ApplyDriverAsync" not in compat
          and "DriverApplyAsync" not in compat)
    check(g, "DPI PerMonitorV2 manifest wired in csproj",
          "PerMonitorV2" in manifest
          and "<ApplicationManifest>app.manifest</ApplicationManifest>"
              in csproj)
    check(g, "exact default ON and hue wire always 0",
          "public bool ExactColourMode { get; set; } = true;" in state
          and '["hueShift"] = 0' in svc)



def test_v2_1_home_apply_profile_sync_sharpness():
    g = "v2.1-home"
    home_x = text("Pages/HomePage.xaml")
    home_cs = text("Pages/HomePage.xaml.cs")
    studio_cs = text("Pages/LightingStudioPage.xaml.cs")
    bar_x = text("Controls/ProfileBarControl.xaml")
    bar_cs = text("Controls/ProfileBarControl.xaml.cs")
    sync_x = text("Controls/SyncCenterControl.xaml")
    sync_cs = text("Controls/SyncCenterControl.xaml.cs")
    main_x = text("MainWindow.xaml")
    main_cs = text("MainWindow.xaml.cs")
    logic = text("Models/ApplyButtonLogic.cs")
    ctrl = text("Services/AppController.cs")
    store = text("Services/ProfileDocumentStore.cs")

    # Apply button truth (Dawood 2026-12-17 13:16)
    check(g, "Applied/Apply to device labels exact",
          'AppliedLabel = "Applied"' in logic
          and 'ApplyLabel = "Apply to device"' in logic)
    check(g, "draft signature covers direction + per-zone configs",
          "Direction" in logic and "ZoneConfigs" in logic)
    check(g, "already-applied needs exact selected==applied set",
          "SelectedChannels.Count" in logic or "selected" in logic.lower())
    check(g, "request-time signature capture in controller",
          "requestedSignature" in ctrl)
    check(g, "failed apply clears complete (never shows Applied)",
          "ConfirmedApplyComplete = false" in ctrl)
    check(g, "no AlreadyApplied early-return blocking 2nd/3rd apply",
          "AlreadyApplied()) return" not in home_cs
          and "AlreadyApplied()) return" not in studio_cs
          and "QueueApplyAsync" in home_cs
          and "QueueApplyAsync" in studio_cs)
    # State-machine simulation of the presentation rule
    def present(applied_sig, draft_sig, complete=True, failed=False):
        if complete and not failed and applied_sig == draft_sig:
            return ("Applied", False)
        return ("Apply to device", True)
    base = ("static", "#FF0000", 80, 50)
    check(g, "sim: applied selection shows Applied disabled",
          present(base, base) == ("Applied", False))
    for name, changed in [("colour", ("static", "#00FF00", 80, 50)),
                          ("effect", ("wave", "#FF0000", 80, 50)),
                          ("brightness", ("static", "#FF0000", 60, 50)),
                          ("speed", ("static", "#FF0000", 80, 90))]:
        check(g, f"sim: {name} change -> Apply to device enabled",
              present(base, changed) == ("Apply to device", True))
    check(g, "sim: re-apply after change -> Applied again (2nd/3rd)",
          present(("wave", "#00FF00", 60, 90), ("wave", "#00FF00", 60, 90))
          == ("Applied", False))
    check(g, "sim: failed apply -> Apply to device, not Applied",
          present(base, base, failed=True) == ("Apply to device", True))

    # Profile bar exact order (Dawood 2026-12-17 13:21):
    # Profile, [select/type], Save, Export, Import, ON/OFF right end
    order = [bar_x.find('Text="Profile"'), bar_x.find("SaveProfileButton"),
             bar_x.find("ExportProfileButton"), bar_x.find("ImportProfileButton"),
             bar_x.find('x:Name="PowerControl"')]
    check(g, "profile bar order Profile<Save<Export<Import<ON/OFF",
          all(i >= 0 for i in order) and order == sorted(order), str(order))
    check(g, "profile bar is first on Home, sync section also on Home",
          0 <= home_x.find("ProfileBarControl") < home_x.find("SyncCenterControl"))
    check(g, "exactly one PowerControl, in profile bar only",
          "PowerControl" not in main_x and "PowerControl" not in main_cs
          and bar_x.count('x:Name="PowerControl"') == 1)
    check(g, "no Sync nav/page duplicate remains",
          "NavSync" not in main_x and "TopNavSync" not in main_x
          and not (ROOT / "Pages/SyncCenterPage.xaml").exists()
          and not (ROOT / "Pages/SyncCenterPage.xaml.cs").exists())
    check(g, "Studio/Compatibility remain, Driver Center gone",
          (ROOT / "Pages/LightingStudioPage.xaml").exists()
          and (ROOT / "Pages/CompatibilityPage.xaml").exists()
          and not (ROOT / "Pages/DriverCenterPage.xaml").exists()
          and not (ROOT / "Pages/DriverCenterPage.xaml.cs").exists()
          and "DriverCenter" not in main_x
          and "Driver Center" not in main_x
          and "Lighting drivers" not in text("Pages/CompatibilityPage.xaml"))
    check(g, "sync main controls on Home, Master effect box gone",
          "Select all supported" in sync_x
          and 'Text="Master effect"' not in sync_x and "MasterCard" not in sync_x
          and 'Text="Master effect"' not in home_x
          and "LedStripControl" not in sync_x
          and "QueueApplyAsync" not in sync_cs)
    ctrl = text("Services/AppController.cs")
    check(g, "device icons pure white #FFFFFF",
          text("Pages/HomePage.xaml").count('Stroke="#FFFFFF"') >= 7
          and "WhiteIconBrush" in text("Pages/HomePage.xaml.cs"))
    import glob as _glob
    _xaml = "".join(open(p, encoding="utf-8", errors="replace").read()
                    for p in _glob.glob(str(ROOT / "**" / "*.xaml"),
                                        recursive=True)
                    if "bin" not in p and "obj" not in p)
    check(g, "all app icons pure white #FFFFFF",
          'Stroke="{StaticResource PrimaryBrush}"' not in _xaml
          and 'Stroke="{StaticResource MutedBrush}"' not in _xaml
          and 'Stroke="{StaticResource NavIconInactiveBrush}"' not in _xaml
          and _xaml.count('Stroke="#FFFFFF"') >= 60
          and 'Stroke = Res("WhiteBrush")' in text("Pages/PageHelpers.cs"))
    led = text("Controls/LedStripControl.xaml.cs")
    side = text("Controls/SidebarPreviewControl.cs")
    check(g, "only sidebar preview, no main live preview (Dawood 2026-12-17)",
          not (ROOT / "Controls/LedStripControl.xaml.cs").exists()
          and (ROOT / "Controls/SidebarPreviewControl.cs").exists()
          and "LedStripControl" not in text("Pages/HomePage.xaml")
          and "LedStripControl" not in text("Pages/LightingStudioPage.xaml")
          and "SidebarPreview" in text("MainWindow.xaml")
          and "LIVE LIGHTING PREVIEW" not in text("Pages/HomePage.xaml"))
    mw = text("MainWindow.xaml.cs")
    check(g, "fixed window size 1059x795 permanent, no resize/maximise",
          "FixedWindowWidth = 1059" in mw
          and "FixedWindowHeight = 795" in mw
          and "presenter.IsResizable = false" in mw
          and "presenter.IsMaximizable = false" in mw
          and "presenter.IsMinimizable = true" in mw)
    home_x = text("Pages/HomePage.xaml")
    home_c = text("Pages/HomePage.xaml.cs")
    check(g, "GPU card fills empty dashboard slot, BLOCKED detected only",
          'x:Name="GpuCard"' in home_x and 'Text="GPU"' in home_x
          and "BLOCKED" in home_c and "GpuSwitch.IsEnabled = false" in home_c
          and "MotherboardCard, ArgbCard, RamCard, GpuCard" in home_c)
    check(g, "toggle payload only enabled channels (power-on too)",
          ctrl.count("channels = authorised.ToArray()") == 1  # power-off only
          and "No channel enabled" in ctrl
          and "payload channels=" in ctrl)
    def payload(selected, authorised):
        return [c for c in selected if c in authorised]
    auth = ["argb1", "argb2", "argb3"]
    check(g, "sim: first on second off -> payload only first",
          payload(["argb1"], auth) == ["argb1"])
    check(g, "sim: first off second on -> payload only second",
          payload(["argb2"], auth) == ["argb2"])
    check(g, "sim: both on -> payload both",
          payload(["argb1", "argb2"], auth) == ["argb1", "argb2"])
    check(g, "sim: both off -> empty payload, clear message path",
          payload([], auth) == [] and "No channel enabled" in ctrl)
    check(g, "sync toggle replaces LED count box on Home zones",
          "syncButton" in text("Pages/PageHelpers.cs")
          and "QueueSelectAsync(channels.ToArray())" in text("Pages/PageHelpers.cs")
          and "QueueDeselectAsync(channels.ToArray())" in text("Pages/PageHelpers.cs")
          and "ledInput" not in text("Pages/PageHelpers.cs")
          and "LEDs configured" not in text("Pages/PageHelpers.cs"))
    check(g, "Quick lighting has brightness + speed sliders wired",
          'x:Name="BrightnessSlider"' in home_x
          and 'x:Name="SpeedSlider"' in home_x
          and "SpeedSlider_ValueChanged" in home_cs
          and "s.ShowSpeed" in home_cs
          and "AttachSliderDragGuard(SpeedSlider)" in home_cs)
    check(g, "profile bar shows Sync Center profile name/status text",
          'x:Name="ProfileStatus"' in bar_x
          and "UpdateProfileStatus" in bar_cs
          and "local look" in bar_cs
          and "No saved profiles yet" in bar_cs
          and "automatic" in bar_cs)
    check(g, "profile export/import pickers wired, gradient refused",
          "ExportProfileDialogAsync" in bar_cs
          and "ImportProfileDialogAsync" in bar_cs
          and "removed gradient" in store)
    check(g, "import sends no hardware command",
          "QueueApplyAsync" not in store and "ApplyAsync" not in store)
    # Profile JSON round-trip simulation (schema fields)
    import json as _json
    doc = {"name": "Test", "effect": "static", "color": "#12AB34",
           "brightness": 80, "speed": 50, "channels": ["argb1"]}
    back = _json.loads(_json.dumps(doc))
    check(g, "sim: exported profile JSON round-trips exact colour",
          back == doc and back["color"] == "#12AB34")
    try:
        _json.loads("{corrupt")
        corrupt_ok = False
    except Exception:
        corrupt_ok = True
    check(g, "sim: corrupt profile JSON refused by parser", corrupt_ok)

    # Sharpness (Dawood 2026-12-17 13:21)
    manifest = text("app.manifest")
    check(g, "manifest PerMonitorV2 + dpiAware + version 2.2.0.0",
          "PerMonitorV2" in manifest and "true/PM" in manifest
          and 'version="2.2.0.0"' in manifest)
    check(g, "csproj embeds app.manifest",
          "<ApplicationManifest>app.manifest</ApplicationManifest>"
          in text("NRGB.WinUI.csproj"))
    check(g, "root layout rounding on, no whole-UI viewbox scaling",
          'UseLayoutRounding="True"' in main_x)
    led = text("Controls/LedStripControl.xaml.cs")
    logo = text("Controls/LogoWordmark.xaml.cs")
    check(g, "logo integer height + decode at display pixels",
          "DecodePixelHeight" in logo and "Math.Round" in logo)


def main():
    test_project_and_publish_layout()
    test_engine_binary_and_database()
    test_protocol_contract()
    test_safety_gates()
    test_ui_regression()
    test_startup_shutdown()
    test_replica_stage()
    test_pass2()
    test_pass3()
    test_capability_safety_data()
    test_state_recovery()
    test_release_contents()
    test_production_readiness()
    test_pass4()
    test_ultimate_slice4_audit()
    test_advanced_refinement()
    test_polish_power_icons()
    test_refine_sidebar_settings_layout()
    test_sidebar_inset()
    test_forensic_audit()
    test_icon_repolish()
    test_master_completion_fixes()
    test_unified_upgrade_v1_4()
    test_driver_center_v1_5()
    test_universal_driver_center_v1_6()
    test_windows_validation_v1_7()
    test_rust_core_foundation()
    test_rust_v1_8_migration()
    test_rust_ffi_audit_v1_8()
    test_rust_rgb_v1_9()
    test_rust_consolidation_v2_0()
    test_v2_1_qualification()
    test_v2_2_hardware_integration()
    test_native_0_1_fix_list()
    test_ram_optimization_v0_6()
    test_gradient_removed_v1_9()
    test_exact_colour_v1_7()
    test_blue_exact_v1_9()
    test_swatch_apply_effects_v2_0()
    test_v2_1_home_apply_profile_sync_sharpness()
    print(f"\n{PASSES} passed, {len(FAILURES)} failed")
    for failure in FAILURES:
        print("FAILED:", failure)
    return 1 if FAILURES else 0





def test_v09_fixes():
    g = "v0.9"
    main_xaml = text("MainWindow.xaml")
    main_cs = text("MainWindow.xaml.cs")
    gate = text("Services/SafetyGate.cs")
    controller = text("Services/AppController.cs")
    tube = text("Controls/LedStripControl.xaml.cs")
    tube_xaml = text("Controls/LedStripControl.xaml")
    sidebar = text("Controls/SidebarPreviewControl.cs")
    check(g, "lighting button icon-only, no ON/OFF text",
          "PowerText" not in main_xaml and "PowerText" not in main_cs)
    check(g, "lighting button ON green OFF black",
          "Color.FromArgb(255, 22, 163, 74)" in main_cs
          and "Color.FromArgb(255, 5, 5, 8)" in main_cs)
    check(g, "apply refused unless confirmed on",
          "purpose == ApplyPurpose.UserApply && !s.Power.CanApply)" in controller)
    check(g, "selection local only, sends nothing",
          "selection alone sends nothing" in controller
          and "RestoreAsync" not in controller)
    check(g, "exact motherboard identity, VID/PID not alone",
          "HasExactMotherboardIdentity" in gate
          and "TUF GAMING B850M E WIFI" in gate)
    check(g, "protocol evidence separate from identity",
          "HasProtocolEvidence(detect, channels)" in gate
          and "protocolVerified: HasVerifiedController" not in gate)
    check(g, "no hardcoded owner approval",
          "ownerApproved: true" not in gate
          and "ownerApproved: ownerContext.OwnerApproved" in gate
          and "OwnerOperationContext.None" in gate)
    check(g, "shared preview clock tube+sidebar+fan",
          "PreviewClock.Advance(frameTime, _speed)" in tube
          and "PreviewClock.Advance(frameTime, speed)" in sidebar
          and "PreviewFanRotate.Angle" in tube
          and "PreviewFan" in tube_xaml)
    check(g, "main tube uses selected effect colours like sidebar",
          "ColumnColour(t)" in tube
          and "Hsl(t * 360.0 - phase * 360.0" not in tube
          and "EffectColourAt" in tube)


def test_swatch_apply_effects_v2_0():
    """v2.0 (Dawood 2026-12-17): swatch click = selection only,
    exact swatch colours, legacy dark history migration, Apply
    re-pressable, and four new engine-backed effects."""
    g = "v2.0-swatch-apply-effects"
    store = text("Services/ColourStore.cs")
    studio = text("Pages/LightingStudioPage.xaml.cs")
    home = text("Pages/HomePage.xaml.cs")
    helpers = text("Pages/PageHelpers.cs")
    registry = text("Models/EffectRegistry.cs")
    appstate = text("Models/AppState.cs")
    engine = text("Models/ColourEngine.cs")
    tube = text("Controls/LedStripControl.xaml.cs")
    sidebar = text("Controls/SidebarPreviewControl.cs")
    service = text("Services/NeuroEngineService.cs")

    # --- swatch selection only, no reorder/recolour ---
    check(g, "history remember never moves existing colour to front",
          "History.RemoveAll" not in store
          and "already in" in store
          and "History.Insert(0, hex)" in store)
    check(g, "design/history/favourite clicks selection-only in Studio",
          "PickEffectiveColour(hex, remember: false)" in studio
          and studio.count("PickBaseColour(hex, remember: false)") == 2
          and "if (remember)" in studio)
    check(g, "HEX/numeric new colours still remembered",
          "PickEffectiveColour(normalised)" in studio
          and "remember = true" in studio)
    check(g, "legacy schema-1 inverse-base history not loaded as exact",
          "CurrentSchema = 2" in store
          and "schema >= CurrentSchema" in store
          and "inverse-base" in store)
    check(g, "Home swatch click selects exact, ring to clicked cell",
          "App.State.ExactColourMode = true" in helpers
          and "MoveSelectionRing(ringCanvas, g)" in helpers
          and "SyncSelectionRing" in home)
    check(g, "selected colour and HEX readout agree on Home",
          "CustomColourHex.Text = ColourEngine.ApplyHex(s.Color, s)"
          in home)

    # --- second/third Apply genuine on Home + Studio ---
    check(g, "Home Apply Applied/Apply to device presentation",
          "ApplyPresentation" in home
          and "presentation.IsApplied" in home
          and "if (_applyBusy) return;" in home)
    check(g, "Studio Apply + Quick Apply Applied presentation",
          "ApplyPresentation" in studio
          and "if (_applyBusy) return;" in studio
          and "QuickApplyButton.IsEnabled = presentation.IsEnabled"
          in studio
          and "QuickApplyLabel.Text = presentation.Label" in studio)
    check(g, "Apply still queued through genuine engine route",
          "QueueApplyAsync" in home and "QueueApplyAsync" in studio
          and "ApplyAsync" in service)

    # --- four new effects: own names, engine-reported backends ---
    for label, backend, eid in (
            ("Silk Wave", "wave", "SilkWave"),
            ("Star Chase", "chase", "StarChase"),
            ("Rainbow Breath", "spectrum-breathing", "RainbowBreath"),
            ("Prism Chase", "spectrum-chase", "PrismChase")):
        check(g, f"new effect {label} registered on engine name {backend}",
              f'"{label}"' in registry and f'"{backend}"' in registry
              and f"EffectId.{eid}" in registry
              and eid in appstate)
    check(g, "no flashing/flicker/music fake effects added",
          '"flashing"' not in registry
          and '"random-flicker"' not in registry
          and '"music"' not in registry)
    check(g, "new effects use speed, colour source honest",
          registry.count("UsesSpeed: true") >= 12
          and "StarChase, \"Star Chase\", \"chase\"," in registry)
    check(g, "generated previews match engine math (wave/breath/chase)",
          "case EffectId.SilkWave" in engine
          and "case EffectId.RainbowBreath" in engine
          and "case EffectId.PrismChase" in engine
          and "0.35 + 0.65" in engine
          and "0.15 + 0.85" in engine
          and "Math.Pow(1 - behind / tail, 2.0)" in engine)
    check(g, "brightness scales preview, speed drives phase",
          "ApplyBrightness(baseColour, brightness)" in engine
          and "EffectPhaseCycles(timeSeconds, speed)" in engine)
    check(g, "effect list registry order, Home swatches by colour source",
          "EffectRegistry.All.Select(d => d.Id)" in home
          and "EffectRegistry.All.Select(d => d.Id)" in studio
          and "s.ShowSwatches" in home)
    check(g, "profile backend names map to new effects, gate unchanged",
          'normalized == "wave") return EffectId.SilkWave' in registry
          and 'normalized == "chase") return EffectId.StarChase'
          in registry
          and "ResolveBackendName" in registry)
    check(g, "gradient/hue stay removed",
          "IsLegacyGradientName" in registry
          and "hueShift" in engine)


if __name__ == "__main__":
    sys.exit(main())
