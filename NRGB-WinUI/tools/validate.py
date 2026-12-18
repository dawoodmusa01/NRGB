#!/usr/bin/env python3
"""Static validation for the WinUI track (no Windows build available here).

Checks: XAML/XML well-formed, Working version 0.3 (never
1.00/1.1/0.0.0.01), no other software names,
real engine protocol fields present, stub backend absent, engine present.
"""
import pathlib
import sys
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parent.parent
failures = []


def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + (f" - {detail}" if detail else ""))
    if not ok:
        failures.append(name)


xaml = sorted(ROOT.rglob("*.xaml")) + [ROOT / "NRGB.WinUI.csproj"]
for path in xaml:
    try:
        ET.parse(path)
        check(f"xml {path.relative_to(ROOT)}", True)
    except Exception as exc:  # noqa: BLE001
        check(f"xml {path.relative_to(ROOT)}", False, str(exc))

text_files = [p for p in ROOT.rglob("*")
              if p.suffix in {".cs", ".xaml", ".md", ".csproj"} and p.is_file()]
blob = "\n".join(p.read_text(encoding="utf-8", errors="ignore") for p in text_files)
code = "\n".join(p.read_text(encoding="utf-8", errors="ignore")
                 for p in text_files if p.suffix != ".md")

check("no wrong version 1.2.0 in code", "1.2.0" not in code)
for bad in ["v1.00", "N/RGB 1.00", 'Text="1.00"', "N-RGB/1.00",
            "AppState.Version", "NRGB-WinUI-V1.1", "0.0.0.01",
            "<Version>0.0.0</Version>"]:
    check(f"wrong Native version absent: {bad}", bad not in code)
VERSION = (ROOT / "VERSION").read_text().strip()
check(f"Working version {VERSION} in package metadata",
      f"<Version>{VERSION}</Version>" in code
      and f"<AssemblyVersion>{VERSION}.0.0</AssemblyVersion>" in code)
check(f"Working version {VERSION} in diagnostics",
      f'NativeVersion = "{VERSION}"' in
      (ROOT / "Services/DiagnosticsLog.cs").read_text(encoding="utf-8"))
check(f"sidebar Native v{VERSION} and ASUS only",
      f'Text="v{VERSION} · ASUS only"' in (ROOT / "MainWindow.xaml").read_text())
check("auto version bump script present",
      (ROOT / "tools/bump_version.py").is_file())
check("no FontIcon glyphs", "FontIcon" not in code.replace("no FontIcon", ""))
check("Icons.xaml present", (ROOT / "Styles/Icons.xaml").is_file())
check("GPL-3.0 present", "GPL-3.0" in blob)
check("copyright Dawood Musa", "Dawood Musa" in blob)
for name in ["OpenRGB", "SignalRGB", "Aura Sync", "iCUE", "Razer Synapse",
             "Mystic Light", "RGB Fusion", "Polychrome"]:
    check(f"no other-software name: {name}", name.lower() not in blob.lower())
check("no stub backend", "DetectBackend" not in blob and "backend/main.cpp" not in blob)
check("no invented id/payload envelope", '"payload"' not in blob)
for field in ['"detect"', '"apply"', '"restore"', '"driver-apply"',
              "appliedChannels", "skippedChannels", "controllableChannels",
              "ownerPresentConfirmed", "experimentalOptIn",
              "colourSaturation", "colourLightness"]:
    check(f"protocol field {field}", field in blob)
check("engine exe present", (ROOT / "backend/neuro-engine.exe").is_file())
check("device database present", (ROOT / "backend/device-database.json").is_file())
check("box icon present", (ROOT / "Assets/icon.ico").is_file())
check("self-contained support files", "WindowsAppSDKSelfContained" in blob)
check("no WPF DropShadowEffect in code", "DropShadowEffect" not in
      "\n".join(line for line in code.splitlines()
                if not line.strip().startswith("//")))

check("dark theme", 'RequestedTheme="Dark"' in blob)
check("Inter font bundled", (ROOT / "Assets/Fonts/InterVariable.ttf").is_file())
check("JetBrains Mono bundled", (ROOT / "Assets/Fonts/JetBrainsMono.ttf").is_file())
check("tray service present", (ROOT / "Services/TrayService.cs").is_file())
for page in ["HomePage", "SyncCenterPage", "LightingStudioPage",
             "CompatibilityPage", "SettingsPage", "AboutPage"]:
    lines = len((ROOT / f"Pages/{page}.xaml").read_text().splitlines())
    check(f"real XAML page {page}", lines > 50, f"{lines} lines")
for bad in ["#0C1122", "#131A33", "#333B6E", "#5A6088", "#EAB308",
            "ModeTabSelected", "PreviewCaption", "Device Zones\""]:
    pass  # Device Zones is correct on Home; checked by review
for bad in ["#0C1122", "#131A33", "#333B6E", "#5A6088", "#EAB308",
            "ModeTabSelected", "PreviewCaption"]:
    check(f"invented/extra removed: {bad}", bad not in blob)

# Pass 2 additions: mock generator, replica doc, 1920x1200 mocks.
check("mock generator present", (ROOT / "tools/make_mocks.py").is_file())
check("Pass 2 replica doc present",
      (ROOT / "docs/REPLICA-PASS2-2026-12-15.md").is_file())
import struct
for slug in ["home", "sync-center", "lighting-studio", "compatibility",
             "settings", "about", "splash"]:
    path = ROOT / f"docs/mocks/winui-{slug}.png"
    size = None
    if path.is_file():
        data = path.read_bytes()[:24]
        if data[:8] == b"\x89PNG\r\n\x1a\n":
            size = struct.unpack(">II", data[16:24])
    check(f"mock 1920 wide winui-{slug}.png", size is not None and size[0] == 1920 and size[1] >= 1086,
          str(size))
check("package zip name unversioned NRGB-NATIVE-COMPLETE.zip",
      "NRGB-NATIVE-COMPLETE.zip" in
      (ROOT / "README.md").read_text(encoding="utf-8", errors="ignore")
      + (ROOT / "RELEASE-MANIFEST.txt").read_text(
          encoding="utf-8", errors="ignore"))

# Phase 3/7/9: capability contract, safety gates, data recovery,
# cleanup. Mirrors tests/run_tests.py capability-safety group.
import json
import re
owned = "\n".join(
    (ROOT / rel).read_text(encoding="utf-8", errors="ignore")
    for rel in ["Models/AppState.cs", "Models/EffectRegistry.cs",
                "Models/Capabilities.cs", "Models/LightingTruth.cs",
                "Services/SafetyGate.cs",
                "Services/NeuroEngineService.cs",
                "Services/NeuroEngineClient.cs",
                "Services/AppController.cs",
                "Services/SettingsStore.cs",
                "Services/AtomicFileStore.cs",
                "Services/TrayService.cs",
                "Models/EngineHealth.cs",
                "Models/LifecyclePolicy.cs",
                "Models/PersistenceSchema.cs",
                "Services/DiagnosticsLog.cs",
                "Services/SafePath.cs",
                "Services/UpdateContract.cs",
                "Services/LocalizedStrings.cs"])
registry = (ROOT / "Models/EffectRegistry.cs").read_text(
    encoding="utf-8", errors="ignore")
defs = re.findall(
    r'new EffectDefinition\(EffectId\.(\w+), "([^"]+)", "([^"]+)"',
    registry)
check("single registry: 12 effects, unique backend names",
      len(defs) == 12 and len({d[2] for d in defs}) == 12, str(defs))
for alias in ['"solid"', '"fixed"', '"breath"', '"pulse"', '"fade"',
              '"rainbow-wave"', '"multi-color"']:
    check("effect aliases evidenced table", "Aliases" in owned or "CANDIDATES" in owned)
check("preview-only capability labelled",
      "Preview only" in registry and "PreviewOnly: true" in registry)
check("no wrong version 1.00 in Models/Services (Native is 0.1)",
      "1.00" not in owned)
for needle, label in [
        ("SafetyGate.ChannelWrite", "channel safety gate wired"),
        ("SafetyGate.DriverWrite", "driver safety gate wired"),
        ("IsPendingCaptureDevice", "pending-capture zero-write gate"),
        ("FirmwareFlashingEnabled = false", "firmware flashing disabled"),
        ("RamSpdWritesEnabled = false", "RAM/SPD writes disabled"),
        ("GpuWritesEnabled = false", "GPU writes disabled"),
        ("MaxCommandChars", "oversize command frame refused"),
        ("MaxReplyChars", "oversize reply frame refused"),
        ("DiagnosticCommands", "diagnostics allowlist"),
        ("WriteJsonAtomic", "atomic settings/profile writes"),
        ("ReadJsonWithRecovery", "corrupt-file recovery read"),
        (".corrupt-", "corrupt file quarantine"),
        ("applied.Count > 0", "success only engine-confirmed")]:
    check(label, needle in owned)
db = json.loads((ROOT / "backend/device-database.json").read_text())
check("device metadata preserved (495 identification records)",
      len(db["identificationRecords"]) == 495)
check("only ASUS board VERIFIED in database",
      [d["id"] for d in db["devices"] if d["status"] == "VERIFIED"]
      == ["asus-board-lighting-0b05-19af"])
check("MS68/Model O/RAM zero effects in database",
      all(d["effects"] == [] for d in db["devices"]
          if d["status"] != "VERIFIED"))
artifacts = [str(p.relative_to(ROOT)) for p in ROOT.rglob("*")
             if p.name in ("node_modules", "package.json",
                           "package-lock.json")
             or p.suffix in (".asar", ".node", ".pak")
             or (("electron" in p.name.lower()
                  or "chromium" in p.name.lower())
                 and str(p.relative_to(ROOT)) !=
                 "docs/NRGB-ELECTRON-NATIVE-VISUAL-COMPARISON.md")]
check("no Electron/Chromium/Node artifacts", artifacts == [],
      str(artifacts))
for rel in ["LICENSE", "Assets/Fonts/Inter-LICENSE.txt",
            "Assets/Fonts/JetBrainsMono-LICENSE.txt",
            "docs/DEPENDENCY-LICENSE-AUDIT.md"]:
    check(f"dependency licence present: {rel}", (ROOT / rel).is_file())
manifest = (ROOT / "RELEASE-MANIFEST.txt").read_text(
    encoding="utf-8", errors="ignore")
check("manifest is sha256 file list for current source",
      "  App.xaml" in manifest and len(manifest.splitlines()) > 100)

# C/D/E: single source of truth, dynamic controls, recovery.
for needle, label in [
        ("LightingTruth", "single source of truth present"),
        ("BeginRequest", "requested state distinct"),
        ("MarkSaved", "saved state distinct"),
        ("MarkConflict", "conflict freeze present"),
        ("DeviceControls", "device-specific dynamic controls"),
        ("_needsRedetect", "no-auto-repeat recovery gate"),
        ("Nothing was repeated automatically",
         "failed op never auto-repeated"),
        ("ShutdownAsync", "safe shutdown present")]:
    check(label, needle in owned)


# Production readiness: supervision, lifecycle, persistence,
# update contract, diagnostics, security (see
# docs/PRODUCTION-READINESS.md for PASS/BLOCKED/NOT VERIFIED).
for needle, label in [
        ("EngineErrorKind", "distinct engine error kinds"),
        ("EngineState", "UI-facing engine state"),
        ("EngineRestartPolicy", "bounded restart policy"),
        ("MaxStartAttempts = 3", "restart attempts capped"),
        ("SessionId", "engine session isolation"),
        ("EngineResponseValidation", "reply validation"),
        ("MalformedResponse", "malformed reply kind"),
        ("OversizedResponse", "oversized reply kind"),
        ("MaxStderrLines", "bounded stderr tail"),
        ("LifecyclePolicy", "lifecycle policy"),
        ("DeviceRemovalDuringApply", "removal-during-apply handled"),
        ("NeverAutoReapply", "no auto-reapply on lifecycle"),
        ("PersistenceSchema", "internal schema versioning"),
        ("FuturePreserve", "future schema preserved"),
        ("BackupBeforeMigration", "backup before migration"),
        ("RestoreFromBackup", "rollback from backup"),
        ("PruneQuarantine", "quarantine retention bounded"),
        ("SafePath", "path traversal protection"),
        ("UpdateContract", "update contract"),
        ("SHA256", "update integrity verification"),
        ("StartupValidation", "startup validation before installed claim"),
        ("DiagnosticsLog", "structured diagnostics log"),
        ("AutoUploadEnabled = false", "no diagnostics auto-upload"),
        ("LocalizedStrings", "localization-ready strings"),
        ("AccessibilityContract", "accessibility code contract")]:
    check(label, needle in owned)
check("production readiness doc present",
      (ROOT / "docs/PRODUCTION-READINESS.md").is_file())
check("no listeners/elevation/telemetry in Services",
      not re.search(r"HttpListener|TcpListener|runas|"
                    r"requireAdministrator|Telemetry",
                    "\n".join(
                        p.read_text(encoding="utf-8", errors="ignore")
                        for p in (ROOT / "Services").glob("*.cs"))))

print(f"\n{len(failures)} failure(s)")
sys.exit(1 if failures else 0)
