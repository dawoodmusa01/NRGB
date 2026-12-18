"""v2.6 (Dawood, 2026-12-17): sidebar preview back to the v1.4
full-fill look, no LED dots. Exact colour / brightness / OFF
behaviour kept. Source-level regression checks."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
def read(p): return (ROOT / p).read_text(encoding="utf-8-sig", errors="replace")
fails = []
def check(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

prev = read("Controls/SidebarPreviewControl.cs")
check("no dots", "DotCount" not in prev and "LayoutDots" not in prev
      and "Ellipse" not in prev)
check("full fill", "_fill.Background = new SolidColorBrush(colour)" in prev)
check("v1.4 generated gradient 24 samples",
      "Enumerable.Range(0, 24)" in prev and "LinearGradientBrush" in prev)
check("rainbow sliding gradient",
      "SlidingGradient(EvenStops(rainbow))" in prev)
check("comet travelling head", "head - tail" in prev and "tip" in prev)
check("spectrum full fill hue rotate", "Hsl(-_phase * 360" in prev)
check("breathing pulse", "0.25 + 0.75" in prev)
check("off dark", "if (!s.LightingEnabled)" in prev
      and "26, 34, 71" in prev)
check("exact brightness scale", "ColourEngine.ApplyBrightness" in prev)
check("incremental phase no jump", "_generatedCycles +=" in prev)
check("preview label present",
      'Text="PREVIEW OF"' in read("MainWindow.xaml"))
prof = read("Controls/ProfileBarControl.xaml.cs")
check("profile dropdown empty item", "EmptyProfileItem" in prof
      and "No saved profiles yet" in prof)
check("profile empty item not a profile",
      "string.Equals(text, EmptyProfileItem" in prof)
check("profile dropdown height", 'MaxDropDownHeight="320"'
      in read("Controls/ProfileBarControl.xaml"))
bar = read("Controls/ProfileBarControl.xaml")
check("profile box dynamic like other boxes",
      'Background="{StaticResource SecondaryBrush}"' in bar
      and 'CornerRadius="12"' in bar
      and 'HorizontalAlignment="Stretch"' in bar)
check("profile dropdown surface pinned",
      'x:Key="ComboBoxPopupBackground" Color="#111834"' in bar
      and 'x:Key="TextControlBackground" Color="#1A2247"' in bar)
check("profile dropdown item style",
      "ComboBox.ItemContainerStyle" in bar
      and 'CornerRadius" Value="10"' in bar)
check("profile dropdown hides cut status text",
      "ProfileCombo_DropDownOpened" in prof
      and "ProfileStatus.Opacity = 0" in prof)
check("version 2.6", "<Version>2.6</Version>" in read("NRGB.WinUI.csproj")
      and read("VERSION").strip() == "2.6")

helpers = read("Pages/PageHelpers.cs")
check("zone row outline back",
      'BorderBrush = Res("BorderBrush")' in helpers
      and 'row.BorderBrush = Res("BorderBrush")' in helpers)
check("zone row no toggle, bulb button",
      "syncToggle" not in helpers
      and "Icon(BulbIcon, 22" in helpers
      and "var syncButton = new Button" in helpers)
check("zone state texts exact",
      '"Selected"' in helpers and '"Non Selected"' in helpers
      and '"Synchronize"' in helpers
      and '"Non Synchronize"' in helpers)
check("zone button no ON/OFF text",
      '"ON"' not in helpers.split("var syncButton")[1].split("Grid.SetColumn(syncButton")[0]
      and '"OFF"' not in helpers.split("var syncButton")[1].split("Grid.SetColumn(syncButton")[0])
home = read("Pages/HomePage.xaml.cs")
studio = read("Pages/LightingStudioPage.xaml.cs")
check("home apply scroll pin",
      "_pinnedScrollOffset = HomeScroll.VerticalOffset" in home
      and "HomeScroll.ViewChanged" in home
      and "HomeScroll.LayoutUpdated" in home
      and "ReleaseScrollPinSoon" in home)
check("studio apply scroll pin",
      "_pinnedScrollOffset = StudioScroll.VerticalOffset" in studio
      and "StudioScroll.ViewChanged" in studio
      and "ReleaseScrollPinSoon" in studio)
check("no scroller focus fix left",
      "HomeScroll.Focus" not in home
      and "StudioScroll.Focus" not in studio)
logic = read("Models/ApplyButtonLogic.cs")
check("second apply re-enables on draft change",
      "DraftMatchesConfirmed" in logic
      and "confirmedSignature == draftSignature" in logic)

print(f"\n{27 - len(fails)}/27 passed")
sys.exit(1 if fails else 0)
