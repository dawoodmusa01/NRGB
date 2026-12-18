import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


class TestNative01FixList(unittest.TestCase):
    def test_a1_a2_toggle_template_and_refresh_guards(self):
        controls = read("Styles/Controls.xaml")
        self.assertIn('Width="52" Height="40"', controls)
        self.assertIn('IsHitTestVisible="False"', controls)
        self.assertIn('To="20" Duration="0:0:0.45"', controls)
        self.assertIn("#FF22C55E", controls)
        for cs in (
            "Pages/SettingsPage.xaml.cs",
            "Pages/HomePage.xaml.cs",
        ):
            src = read(cs)
            self.assertIn(".IsOn !=", src, f"Missing toggle refresh guard in {cs}")

    def test_a3_slider_thumb_and_drag_guards(self):
        controls = read("Styles/Controls.xaml")
        self.assertIn('Width="24" Height="24"', controls)
        for cs in (
            "Pages/HomePage.xaml.cs",
            "Pages/LightingStudioPage.xaml.cs",
        ):
            src = read(cs)
            self.assertIn("_draggingSliders", src, f"Missing slider drag guard in {cs}")
            self.assertIn("AttachSliderDragGuard", src, f"Missing AttachSliderDragGuard in {cs}")

    def test_a4_dropdown_height_and_studio_flyout_style(self):
        controls = read("Styles/Controls.xaml")
        self.assertIn('Property="MaxDropDownHeight" Value="360"', controls)
        studio_xaml = read("Pages/LightingStudioPage.xaml")
        self.assertIn('FlyoutPresenterStyle="{StaticResource NrgbFlyoutPresenterStyle}"', studio_xaml)
        studio_cs = read("Pages/LightingStudioPage.xaml.cs")
        self.assertIn("NrgbFlyoutPresenterStyle", studio_cs)
        self.assertIn("FlyoutPlacementMode.Bottom", studio_cs)

    def test_a5_a6_peripherals_expand_and_scrollviewers(self):
        home_cs = read("Pages/HomePage.xaml.cs")
        self.assertIn("PeripheralsCard.ActualWidth <= 0", home_cs)
        self.assertIn("visual.Clip = null;", home_cs)
        main_xaml = read("MainWindow.xaml")
        self.assertIn("<ScrollViewer", main_xaml)
        for page in (
            "Pages/HomePage.xaml",
            "Controls/SyncCenterControl.xaml",
            "Pages/LightingStudioPage.xaml",
            "Pages/CompatibilityPage.xaml",
            "Pages/DriverCenterPage.xaml",
            "Pages/SettingsPage.xaml",
            "Pages/AboutPage.xaml",
        ):
            xaml = read(page)
            self.assertIn('VerticalScrollMode="Enabled"', xaml, f"ScrollViewer not enabled in {page}")

    def test_b1_b2_b3_led_strip_preview_and_reflection(self):
        led_cs = read("Controls/LedStripControl.xaml.cs")
        self.assertIn("!_customMode && _effect == EffectId.Static;", led_cs)
        self.assertIn("ColourEngine.IsGenerated(_effect);", led_cs)
        led_xaml = read("Controls/LedStripControl.xaml")
        self.assertIn("#FF0C1024", led_xaml)
        sidebar_cs = read("Controls/SidebarPreviewControl.cs")
        self.assertNotIn("if (!s.LightingEnabled) return;", sidebar_cs)

    def test_c1_c2_c3_c4_lighting_power_and_apply_flow(self):
        power_cs = read("Models/LightingPower.cs")
        self.assertIn('_ => "Lighting Off"', power_cs)
        ctrl_cs = read("Services/AppController.cs")
        self.assertIn("finally", ctrl_cs)
        self.assertIn("s.Applying = false;", ctrl_cs)
        helpers_cs = read("Pages/PageHelpers.cs")
        self.assertIn("LightingPowerState.Unknown or _ => ControllableSelectedCount() == 0", helpers_cs)
        main_cs = read("MainWindow.xaml.cs")
        self.assertNotIn("PowerControl", main_cs)

    def test_d1_d2_d3_d4_d5_d6_d8_visual_and_hard_rules(self):
        main_cs = read("MainWindow.xaml.cs")
        self.assertIn("MainFrame.Opacity = 1;", main_cs)
        self.assertIn("DwmSetWindowAttribute", main_cs)
        controls = read("Styles/Controls.xaml")
        self.assertIn('CornerRadius" Value="6"', controls)
        self.assertIn('Padding" Value="12,8"', controls)
        settings_xaml = read("Pages/SettingsPage.xaml")
        self.assertIn('HorizontalAlignment="Stretch"', settings_xaml)
        home_cs = read("Pages/HomePage.xaml.cs")
        self.assertIn('"{r.Name} · {r.Detail}"', home_cs)
        self.assertIn("RamSwitch.IsEnabled = false;", home_cs)

        # Hard rules: version 0.1 and no forbidden competitor names
        csproj = read("NRGB.WinUI.csproj")
        self.assertIn("<Version>0.1</Version>", csproj)
        forbidden = (
            "OpenRGB",
            "SignalRGB",
            "Aura Sync",
            "iCUE",
            "Razer Synapse",
            "Mystic Light",
            "RGB Fusion",
            "Polychrome",
        )
        for p in ROOT.rglob("*"):
            if p.is_file() and p.suffix.lower() in {".cs", ".xaml", ".csproj", ".md"}:
                content = p.read_text(encoding="utf-8", errors="ignore")
                for term in forbidden:
                    self.assertNotIn(term, content, f"Forbidden term {term} in {p}")


if __name__ == "__main__":
    unittest.main()
