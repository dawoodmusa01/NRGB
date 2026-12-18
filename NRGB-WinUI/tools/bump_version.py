#!/usr/bin/env python3
"""Auto version bump: every update raises the minor version.

Single source of truth: VERSION file (e.g. 0.4). Running this script
increments it (0.4 -> 0.5, 0.9 -> 1.0) and rewrites every place the
version belongs: csproj, sidebar, About, tray, diagnostics, Cargo,
installer and README. Run it once per update, before packaging.
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
VERSION_FILE = ROOT / "VERSION"

def current():
    return VERSION_FILE.read_text().strip()

def bump(v):
    major, minor = (int(x) for x in v.split("."))
    minor += 1
    if minor > 9:
        major, minor = major + 1, 0
    return f"{major}.{minor}"

def main():
    old = current()
    new = sys.argv[1] if len(sys.argv) > 1 else bump(old)
    targets = [
        "NRGB.WinUI.csproj", "MainWindow.xaml", "Pages/AboutPage.xaml",
        "Pages/AboutPage.xaml.cs", "Services/TrayService.cs",
        "Services/DiagnosticsLog.cs", "rust/Cargo.toml",
        "installer/NRGB-Setup.iss", "installer/README.md", "README.md",
    ]
    for rel in targets:
        p = ROOT / rel
        if not p.is_file():
            continue
        t = p.read_text(encoding="utf-8", errors="ignore")
        # Boundary-aware replacements: a plain replace of
        # "1.0.0" inside the already-bumped "1.1.0.0" would
        # corrupt it to "1.1.1.0".
        t2 = re.sub(rf"(?<![\d.]){re.escape(old)}\.0\.0(?![\d.])",
                    f"{new}.0.0", t)
        t2 = re.sub(rf"(?<![\d.]){re.escape(old)}\.0(?![\d.])",
                    f"{new}.0", t2)
        t2 = re.sub(rf"(?<![\d.]){re.escape(old)}(?![\d.])", new, t2)
        if t2 != t:
            p.write_text(t2, encoding="utf-8")
            print(f"updated {rel}")
    VERSION_FILE.write_text(new + "\n")
    print(f"version {old} -> {new}")

if __name__ == "__main__":
    main()
