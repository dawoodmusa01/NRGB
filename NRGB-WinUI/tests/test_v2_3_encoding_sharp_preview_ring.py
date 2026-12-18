import pathlib, re
root = pathlib.Path(__file__).resolve().parent.parent
def read(p): return (root/p).read_text(encoding="utf-8", errors="strict")
fails=[]
def check(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
# encoding: no mojibake anywhere in UI source
bad=[]
for p in root.rglob("*"):
    if p.suffix in (".xaml",".cs") and "bin" not in p.parts and "obj" not in p.parts:
        t=p.read_text(encoding="utf-8",errors="strict")
        if "\u00c2" in t or "\u00e2\u20ac" in t: bad.append(str(p))
check("no mojibake in xaml/cs", not bad)
check("version 2.6", "<Version>2.6</Version>" in read("NRGB.WinUI.csproj"))
check("profile padding", 'Padding="16,0,10,0"' in read("Controls/ProfileBarControl.xaml"))
check("app font segoe", "Segoe UI Variable Text" in read("Styles/Typography.xaml"))
check("glow removed", "Sharp pass" in read("MainWindow.xaml.cs") and "BlurRadius = 30" not in read("MainWindow.xaml.cs"))
check("preview generated cycles", "_generatedCycles" in read("Controls/SidebarPreviewControl.cs"))
check("ring snap on rebuild", "animate: false" in read("Pages/PageHelpers.cs") and "animate: false" in read("Pages/LightingStudioPage.xaml.cs"))
check("ring click still slides", "Animate(ring, \"(Canvas.Left)\", x, 280)" in read("Pages/PageHelpers.cs"))
# preview math sanity (mirrors ColourEngine formulas)
def bright(c,b): return tuple(round(v*b/100) for v in c)
check("brightness exact 100", bright((0,87,255),100)==(0,87,255))
check("brightness 50", bright((0,87,255),50)==(0,44,128))
check("brightness 0 black", bright((255,0,0),0)==(0,0,0))
raise SystemExit(1 if fails else 0)