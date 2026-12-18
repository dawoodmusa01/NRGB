"""Ultra-sharp DPI + profile-grey + side-preview fixes (2026-12-17)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="ignore")


class TestDpiSharp(unittest.TestCase):
    def test_manifest_per_monitor_v2(self):
        m = read("app.manifest")
        self.assertIn("PerMonitorV2", m)
        self.assertIn("true/PM", m)

    def test_muted_contrast_brightened_token_kept(self):
        c = read("Styles/Colors.xaml")
        self.assertIn('x:Key="MutedBrush" Color="#C9D0F0"', c)
        self.assertIn('x:Key="CrispMutedBrush" Color="#E2E7FF"', c)
        self.assertIn('x:Key="NavLabelInactiveBrush" Color="#E2E7FF"', c)

    def test_glow_tightened(self):
        mw = read("MainWindow.xaml.cs")
        self.assertNotIn("BlurRadius = 30", mw)  # v2.3 glow removed
        self.assertIn("Sharp pass", mw)

    def test_no_tiny_preview_label(self):
        self.assertNotIn('Text="PREVIEW OF" FontSize="11"',
                         read("MainWindow.xaml"))


class TestProfileNeverGreys(unittest.TestCase):
    def test_buttons_always_enabled(self):
        cs = read("Controls/ProfileBarControl.xaml.cs")
        for name in ("ExportProfileButton", "SaveProfileButton",
                     "ImportProfileButton", "ProfileCombo"):
            self.assertIn(f"{name}.IsEnabled = true", cs)
        self.assertNotIn("IsEnabled = !_busy", cs)
        self.assertNotIn("IsEnabled = false", cs)

    def test_export_without_profile_messages(self):
        cs = read("Controls/ProfileBarControl.xaml.cs")
        self.assertIn("Select a saved profile first, then Export.", cs)


class TestSidePreviewExact(unittest.TestCase):
    def setUp(self):
        self.cs = read("Controls/SidebarPreviewControl.cs")

    def test_brightness_scale_applied(self):
        self.assertIn("ColourEngine.ApplyBrightness", self.cs)
        self.assertNotIn("_fill.Opacity = brightness", self.cs)

    def test_off_state_shown(self):
        self.assertIn("if (!s.LightingEnabled)", self.cs)

    def test_v14_full_fill_no_dots(self):
        self.assertIn("_fill.Background = new SolidColorBrush(colour)", self.cs)
        self.assertNotIn("DotCount", self.cs)


if __name__ == "__main__":
    unittest.main()
