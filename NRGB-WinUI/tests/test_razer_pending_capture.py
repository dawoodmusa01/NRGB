"""Razer mouse/keyboard scaffold checks (owner order 2026-12-17).

Structure now, capture later: identity/detection only, label always
PENDING CAPTURE, zero writes, no guessed packets. Enabling control
requires a capture verified on real Razer hardware.
"""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="ignore")


class TestRazerPendingCapture(unittest.TestCase):
    def setUp(self):
        self.adapters = read("Services/ManufacturerAdapters.cs")
        self.service = read("Services/DeviceIntelligenceService.cs")
        self.gate = read("Services/SafetyGate.cs")
        self.intel = read("Models/DeviceIntelligence.cs")
        self.catalogue = read("Services/DevicePluginCatalogue.cs")
        self.settings = read("Pages/SettingsPage.xaml.cs")
        self.db = json.loads(read("backend/device-database.json"))
        self.targets = json.loads(
            read("backend/device-target-catalogue.json"))["targets"]

    def test_adapter_registered_before_generic(self):
        self.assertIn("class RazerPeripheralAdapter", self.adapters)
        self.assertIn('"razer-pending-capture"', self.adapters)
        self.assertLess(self.service.index("RazerPeripheralAdapter"),
                        self.service.index("GenericDeviceAdapter"))

    def test_adapter_always_pending_capture_zero_write(self):
        start = self.adapters.index("class RazerPeripheralAdapter")
        end = self.adapters.index("class GSkillRamAdapter")
        body = self.adapters[start:end]
        self.assertIn("CapabilityStatus.PendingCapture", body)
        self.assertIn("SafeWriteSupported: false", body)
        self.assertIn("SupportedZones: Array.Empty<string>()", body)
        self.assertIn("SupportedEffects: Array.Empty<string>()", body)
        self.assertNotIn("SafeWriteSupported: true", body)
        self.assertNotIn("CapabilityStatus.Verified", body)
        self.assertIn("PENDING CAPTURE", body)

    def test_identity_vid_1532(self):
        self.assertIn('normVid == "1532") return "Razer"', self.intel)
        self.assertIn('NormalizeUsbId(driver.Vid) == "1532"', self.gate)
        self.assertIn('vid == "1532"', self.catalogue)
        self.assertIn('"Razer", StringComparison.OrdinalIgnoreCase',
                      self.settings)

    def test_database_records_identity_only(self):
        razer = [r for r in self.db["identificationRecords"]
                 if r["manufacturer"] == "Razer"]
        self.assertEqual(len(razer), 26)
        for r in razer:
            self.assertEqual(r["vid"], "0x1532")
            self.assertEqual(r["driverFamily"], "razer-pending-capture")
            self.assertEqual(r["status"], "DETECTED ONLY")
            self.assertEqual(r["effects"], [])
            self.assertIn("PENDING CAPTURE", r["knownIssues"])
        mouse_kb = [r for r in razer
                    if r["category"] in ("mouse", "keyboard")]
        self.assertGreaterEqual(len(mouse_kb), 20)

    def test_target_catalogue_mouse_keyboard_pending(self):
        razer = [t for t in self.targets if t["brand"] == "Razer"
                 and t["category"] in ("mouse", "keyboard") and t["pid"]]
        self.assertGreaterEqual(len(razer), 40)
        for t in razer:
            self.assertEqual(t["vid"], "1532")
            self.assertEqual(t["status"], "PENDING CAPTURE")

    def test_no_verified_razer_anywhere(self):
        for r in self.db["identificationRecords"] + self.db["devices"]:
            if r.get("manufacturer") == "Razer":
                self.assertNotEqual(r["status"], "VERIFIED")


if __name__ == "__main__":
    unittest.main()
