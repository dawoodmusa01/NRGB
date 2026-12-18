import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestRustRgbV19(unittest.TestCase):
    def setUp(self):
        self.effects_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/effects.rs").read_text(encoding="utf-8")
        self.caps_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/capabilities.rs").read_text(encoding="utf-8")
        self.adapters_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/adapters.rs").read_text(encoding="utf-8")
        self.conflict_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/conflict.rs").read_text(encoding="utf-8")
        self.sync_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/sync.rs").read_text(encoding="utf-8")
        self.sched_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/scheduler.rs").read_text(encoding="utf-8")
        self.trans_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/transport.rs").read_text(encoding="utf-8")
        self.ffi_rs = (ROOT / "rust/crates/nrg-ffi/src/lib.rs").read_text(encoding="utf-8")
        self.bridge_cs = (ROOT / "Services/RustCoreBridge.cs").read_text(encoding="utf-8")
        self.studio_cs = (ROOT / "Pages/LightingStudioPage.xaml.cs").read_text(encoding="utf-8")

    def test_all_19_effects_migrated(self):
        for eff_id in [
            "rainbow", "static", "breathing", "spectrum-cycle", "comet", "gradient",
            "custom-rainbow", "multi-colour", "aurora", "plasma", "fire", "ocean",
            "colour-wave", "colour-chase", "gradient-flow", "pulse", "strobe",
            "reactive", "colour-transition",
        ]:
            self.assertIn(f'id: "{eff_id}"', self.effects_rs)

    def test_zero_write_capability_states_and_asus_b850m_priority(self):
        for state in ["PendingCapture", "DetectedOnly", "Unsupported", "NotVerified", "Blocked"]:
            self.assertIn(state, self.caps_rs)
        self.assertIn("TUF GAMING B850M-E WIFI", self.adapters_rs)
        self.assertIn("PendingCapture", self.adapters_rs)
        self.assertIn("auto_terminated_third_party: false", self.conflict_rs)
        self.assertIn("MockRgbTransport", self.trans_rs)
        self.assertIn("NOT PHYSICAL HARDWARE", self.trans_rs)

    def test_sync_scheduler_and_ffi_integration(self):
        self.assertIn("RgbSyncCoordinator", self.sync_rs)
        self.assertIn("RgbEffectScheduler", self.sched_rs)
        for sym in [
            "nrg_v19_capabilities",
            "nrg_rgb_list_effects_json",
            "nrg_rgb_preview_effect_json",
            "nrg_rgb_inspect_asus_b850m_e_wifi_json",
            "nrg_rgb_list_adapters_json",
        ]:
            self.assertIn(sym, self.ffi_rs)
            self.assertIn(sym, self.bridge_cs)
        self.assertIn("RustCoreBridge.TryPreviewRgbEffectJson", self.studio_cs)

    def test_v19_documentation_complete(self):
        for doc in [
            "docs/RUST-RGB-ENGINE.md",
            "docs/RGB-EFFECT-MIGRATION.md",
            "docs/RGB-HARDWARE-CAPABILITIES.md",
            "docs/RGB-MANUFACTURER-ADAPTERS.md",
            "docs/RGB-TRANSPORT-SECURITY.md",
            "docs/RGB-SYNCHRONIZATION.md",
            "docs/RGB-PERFORMANCE.md",
        ]:
            self.assertTrue((ROOT / doc).is_file(), f"Missing {doc}")


if __name__ == "__main__":
    unittest.main()
