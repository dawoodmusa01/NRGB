"""Stage 1 plugin-model / canvas / dynamic-detection checks.

Static contract checks in the style of the other test files: the
plugin model exists with identity, canvas size, LED positions,
settings and lifecycle; the verified ASUS headers sit in that
model; detection lists only present devices with honest labels;
no other software's name or copied material is present.
"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="ignore")


class TestStage1PluginCanvas(unittest.TestCase):
    def setUp(self):
        self.plugin = read("Models/DevicePlugin.cs")
        self.canvas = read("Models/LightingCanvas.cs")
        self.catalogue = read("Services/DevicePluginCatalogue.cs")
        self.discovery = read("Services/DeviceIntelligenceService.cs")
        self.adapters = read("Services/ManufacturerAdapters.cs")

    def test_plugin_model_contract(self):
        for symbol in [
            "PluginIdentity", "PluginCanvasSize", "LedPosition",
            "PluginSettingDefinition", "PluginSettings",
            "PluginFrame", "PluginResult", "IDevicePlugin",
            "Initialize", "Render", "Shutdown",
            "Vid", "Pid", "StatusLabel",
        ]:
            self.assertIn(symbol, self.plugin, symbol)

    def test_canvas_model_contract(self):
        for symbol in [
            "LightingCanvas", "CanvasPlacement", "CanvasLedMapping",
            "CanvasEffect", "Place", "Mappings", "Sample",
            "QuarterTurns",
        ]:
            self.assertIn(symbol, self.canvas, symbol)
        # Unknown-layout devices are refused, never invented.
        self.assertIn("no known LED", self.canvas)
        self.assertIn("overlap", self.canvas)

    def test_verified_asus_in_plugin_model(self):
        self.assertIn("AsusHeaderPlugin", self.catalogue)
        self.assertIn("HasVerifiedController", self.catalogue)
        self.assertIn("ConfiguredLeds", self.catalogue)
        self.assertIn("IsVerifiedChannelName", self.catalogue)
        self.assertIn("IsBlockedZone", self.catalogue)
        # Render validates only; no direct hardware write here.
        self.assertNotIn("ApplyAsync", self.catalogue)
        self.assertNotIn("driver-apply", self.catalogue)

    def test_honest_labels_and_zero_write(self):
        for label in ["DETECTED ONLY", "PENDING CAPTURE", "BLOCKED",
                      "NOT VERIFIED", "VERIFIED"]:
            self.assertIn(label, self.plugin + self.catalogue, label)
        self.assertIn("DetectedOnlyPlugin", self.catalogue)
        self.assertIn("no commands are sent", self.catalogue)
        # RAM blocked, known peripherals pending capture.
        self.assertIn("CapabilityStatus.Blocked", self.catalogue)
        self.assertIn("CapabilityStatus.PendingCapture",
                      self.catalogue)

    def test_dynamic_detection_only_present(self):
        self.assertIn("detect.Drivers.Where(d => d.Present)",
                      self.catalogue)
        self.assertIn("detect.Devices.Where(d => d.Present)",
                      self.catalogue)
        self.assertIn("BackendUnavailable", self.catalogue)
        self.assertIn("BackendMessage", self.catalogue)
        # Discovery shares the same truth.
        self.assertIn("detect.BackendUnavailable", self.discovery)
        self.assertIn("driver.Present", self.discovery)
        self.assertIn("DevicePluginCatalogue.Build", self.discovery)
        self.assertIn("LastCatalogue", self.discovery)

    def test_named_device_status_from_engine(self):
        # Engine status word first, free-text detail only as fallback.
        self.assertIn("device.Status", self.adapters)
        self.assertIn("device.Category", self.adapters)

    def test_no_other_software_material(self):
        blob = (self.plugin + self.canvas + self.catalogue).lower()
        for name in ["signalrgb", "openrgb", "icue", "razer",
                     "mystic light", "rgb fusion", "polychrome",
                     "aura sync"]:
            self.assertNotIn(name, blob, name)


if __name__ == "__main__":
    unittest.main()
