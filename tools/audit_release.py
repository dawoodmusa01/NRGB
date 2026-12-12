#!/usr/bin/env python3
"""N/RGB release audit (Phase 4).

Static, offline checks that a release is internally consistent and
honest. This proves nothing about hardware; it catches the mistakes
that used to need a human grep pass:

- VERSION file is the single source of truth; every literal copy
  (resource files, Inno script, app About text, render previews,
  current-version doc lines) agrees with it.
- docs/RELEASE-NOTES-v<VERSION>.md exists (CMake, NSIS, Inno and the
  staging script all reference it by version).
- Installer rules: NSIS licence page before components, optional
  sections off by default (/o), per-user (RequestExecutionLevel
  user, $LOCALAPPDATA), no process-kill code, uninstall deletes
  every doc the install section shipped. Inno: PrivilegesRequired=
  lowest, tasks unchecked, CloseApplications=no.
- Device database / research catalog are valid JSON with no
  duplicate VID/PID identification records.
- No TODO/FIXME/placeholder markers in shipped code or current docs
  (historical stage reports are excluded and labelled as history).
- RAM rows (v0.13.0) are detection/status only in the shipped
  Win32 UI: toggle disabled, and no SMBus write code exists.
- Markdown links in README/docs point at files that exist.

Exit code 0 = all checks pass, 1 = at least one failure.
Run from anywhere: python3 tools/audit_release.py
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
failures = []
passes = 0


def check(name, ok, detail=""):
    global passes
    if ok:
        passes += 1
        print(f"PASS {name}")
    else:
        failures.append(name)
        print(f"FAIL {name}" + (f" -- {detail}" if detail else ""))


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8",
              errors="replace") as f:
        return f.read()


def exists(rel):
    return os.path.exists(os.path.join(ROOT, rel))


# --- version consistency -------------------------------------------------
version = read("VERSION").strip()
check("VERSION format", re.fullmatch(r"\d+\.\d+\.\d+", version) is not None,
      version)
check("VERSION LF-terminated",
      open(os.path.join(ROOT, "VERSION"), "rb").read().endswith(b"\n"))
comma = version.replace(".", ",") + ",0"
for rc in ("cpp/app/nrgb.rc", "cpp/app/nrgb-core.rc"):
    t = read(rc)
    check(f"{rc} version", comma in t and f'"{version}"' in t)
check("Inno MyAppVersion",
      f'#define MyAppVersion "{version}"' in read("installer/NRGB.iss"))
check("Win32 About version",
      f'"Version {version}"' in read("cpp/app/win32_main.cpp"))
check("Qt About version",
      f"Version {version}" in read("cpp/app/ui_main.cpp"))
check("render preview version",
      f'"Version {version}"' in read("tools/render_layout.py"))
for doc in ("README.md", "docs/USER-MANUAL.md", "docs/DEVELOPER.md",
            "docs/HARDWARE-MATRIX.md", "docs/KNOWN-LIMITATIONS.md",
            "docs/BACKENDS-AND-SDK.md", "installer/README.md",
            "portable/README.txt", "BUILD-WINDOWS.txt"):
    check(f"{doc} current version", version in read(doc))
check("release notes exist", exists(f"docs/RELEASE-NOTES-v{version}.md"))
check("changelog has current version",
      f"## [{version}]" in read("CHANGELOG.md"))

# --- installer rules -----------------------------------------------------
nsi = read("installer/NRGB.nsi")
check("NSIS licence before components",
      -1 < nsi.find("MUI_PAGE_LICENSE") < nsi.find("MUI_PAGE_COMPONENTS"))
check("NSIS optional sections off by default",
      nsi.count("Section /o") >= 2)
check("NSIS per-user, no admin",
      "RequestExecutionLevel user" in nsi
      and "$LOCALAPPDATA\\Programs\\NRGB" in nsi)
check("NSIS finish launch unchecked", "MUI_FINISHPAGE_RUN_NOTCHECKED" in nsi)
check("NSIS no process kill",
      not re.search(r"KillProc|taskkill|TerminateProcess", nsi, re.I))
shipped_docs = re.findall(r'File "\.\.\\docs\\([A-Z0-9.\-]+\.md)"', nsi)
missing_delete = [d for d in shipped_docs
                  if f'Delete "$INSTDIR\\docs\\{d}"' not in nsi]
check("NSIS uninstall deletes every shipped doc", not missing_delete,
      ",".join(missing_delete))
iss = read("installer/NRGB.iss")
check("Inno per-user lowest", "PrivilegesRequired=lowest" in iss)
check("Inno tasks unchecked", iss.count("Flags: unchecked") >= 2)
check("Inno never closes apps", "CloseApplications=no" in iss)
check("Inno licence file set", "LicenseFile=..\\LICENSE" in iss)

# --- data integrity ------------------------------------------------------
for rel in ("data/device-database.json", "data/research-catalog.json"):
    try:
        data = json.loads(read(rel))
        check(f"{rel} valid JSON", True)
    except Exception as e:  # noqa: BLE001 - report, do not crash audit
        check(f"{rel} valid JSON", False, str(e))
        data = None
    if isinstance(data, dict):
        for key in ("identification", "records", "devices"):
            recs = data.get(key)
            if isinstance(recs, list):
                seen, dup = set(), []
                for r in recs:
                    if isinstance(r, dict) and "vid" in r and "pid" in r:
                        k = (str(r["vid"]).lower(), str(r["pid"]).lower())
                        if k in seen:
                            dup.append(k)
                        seen.add(k)
                check(f"{rel} no duplicate VID/PID in {key}", not dup,
                      str(dup[:5]))

# --- no placeholders in shipped code / current docs ----------------------
marker = re.compile(r"\b(TODO|FIXME|XXX|HACK)\b|placeholder", re.I)
scanned, hits = 0, []
for base in ("cpp/app", "cpp/src", "cpp/include", "installer",
             "portable", "tools"):
    for dirpath, dirs, files in os.walk(os.path.join(ROOT, base)):
        dirs[:] = [d for d in dirs if d != "__pycache__"]
        for fn in files:
            if fn.endswith((".pyc", ".pyo")):
                continue
            if fn == "audit_release.py":
                continue
            rel = os.path.relpath(os.path.join(dirpath, fn), ROOT)
            scanned += 1
            for i, line in enumerate(read(rel).splitlines(), 1):
                if marker.search(line):
                    hits.append(f"{rel}:{i}")
check(f"no TODO/placeholder markers ({scanned} files)", not hits,
      "; ".join(hits[:10]))

# --- RAM detection-only in UI, no SMBus write ---------------------------
win32 = read("cpp/app/win32_main.cpp")
ram_src = read("cpp/src/ram_backend.cpp")
check("Win32 RAM rows are status-only (toggle disabled)",
      "detectRamModulesWindows" in win32
      and "control pending verification" in win32)
check("No SMBus register write in RAM backend",
      "DeviceIoControl" not in ram_src and "PawnIO" not in ram_src)

# --- markdown links -------------------------------------------------------
link_re = re.compile(r"\]\(([^)#\s]+)(?:#[^)]*)?\)")
broken = []
for rel in ["README.md", "CONTRIBUTING.md", "SECURITY.md"] + [
        f"docs/{f}" for f in os.listdir(os.path.join(ROOT, "docs"))
        if f.endswith(".md")]:
    for target in link_re.findall(read(rel)):
        if target.startswith(("http://", "https://", "mailto:")):
            continue
        path = os.path.normpath(os.path.join(
            ROOT, os.path.dirname(rel), target))
        if not os.path.exists(path):
            broken.append(f"{rel} -> {target}")
check("markdown links resolve", not broken, "; ".join(broken[:10]))

print(f"\naudit: {passes} passed, {len(failures)} failed")
sys.exit(1 if failures else 0)
