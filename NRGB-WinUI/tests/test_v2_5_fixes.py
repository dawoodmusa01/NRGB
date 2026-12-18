"""v2.5 fixes (Dawood, 2026-12-17): profile bar inset, only
Minimize/Close caption buttons, sidebar preview dot inset,
Apply must not scroll the page to the top, About version
reads the assembly. Source-level regression checks."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
def read(p): return (ROOT / p).read_text(encoding="utf-8-sig", errors="replace")
fails = []
def check(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

prof = read("Controls/ProfileBarControl.xaml")
check("profile bar left padding", 'Padding="16,12,12,12"' in prof)
check("profile placeholder padding", 'Padding="20,0,10,0"' in prof)
check("profile label present", 'Text="Profile"' in prof)

mw_x = read("MainWindow.xaml"); mw_c = read("MainWindow.xaml.cs")
check("minimize button present", 'x:Name="CaptionMinimizeButton"' in mw_x)
check("close button present", 'x:Name="CaptionCloseButton"' in mw_x)
check("no maximise button in xaml", "CaptionMaximize" not in mw_x and "Maximise" not in mw_x)
check("system title bar off", "SetBorderAndTitleBar(true, false)" in mw_c)
check("maximizable off", "presenter.IsMaximizable = false" in mw_c)
check("fixed size kept", "FixedWindowWidth = 1059" in mw_c and "FixedWindowHeight = 795" in mw_c)
check("sidebar version from assembly", "SidebarVersionText.Text" in mw_c and "AppVersionText()" in mw_c)

prev = read("Controls/SidebarPreviewControl.cs")
check("preview v1.4 full fill (v2.6)", "_fill.Background = new SolidColorBrush(colour)" in prev and "DotCount" not in prev)
check("preview label present", 'Text="PREVIEW OF"' in mw_x)

home = read("Pages/HomePage.xaml.cs"); studio = read("Pages/LightingStudioPage.xaml.cs")
check("home apply keeps scroll", "HomeScroll.VerticalOffset" in home and "HomeScroll.ChangeView(null, scrollOffset" in home)
check("studio apply keeps scroll", "StudioScroll.VerticalOffset" in studio and "StudioScroll.ChangeView(null, scrollOffset" in studio)
check("home focus guard", home.count("HomeScroll.Focus(FocusState.Programmatic)") >= 2)
check("studio focus guard", studio.count("StudioScroll.Focus(FocusState.Programmatic)") >= 2)

about_x = read("Pages/AboutPage.xaml"); about_c = read("Pages/AboutPage.xaml.cs")
check("about no stale 2.3", "2.3" not in about_x)
check("about version from assembly", "MainWindow.AppVersionText()" in about_c)

csproj = read("NRGB.WinUI.csproj")
check("csproj version 2.6", "<Version>2.6</Version>" in csproj and "<FileVersion>2.6.0.0</FileVersion>" in csproj)

print(f"\n{len(fails)} failure(s)")
sys.exit(1 if fails else 0)
