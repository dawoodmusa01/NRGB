import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestRustV18Migration(unittest.TestCase):
    def setUp(self):
        self.core_rs = (ROOT / "rust/crates/nrg-core/src/lib.rs").read_text(encoding="utf-8")
        self.hw_rs = (ROOT / "rust/crates/nrg-hardware/src/lib.rs").read_text(encoding="utf-8")
        self.intel_rs = (ROOT / "rust/crates/nrg-driver-intelligence/src/lib.rs").read_text(encoding="utf-8")
        self.sec_rs = (ROOT / "rust/crates/nrg-security/src/lib.rs").read_text(encoding="utf-8")
        self.trans_rs = (ROOT / "rust/crates/nrg-transport/src/lib.rs").read_text(encoding="utf-8")
        self.rgb_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/lib.rs").read_text(encoding="utf-8")
        self.ffi_rs = (ROOT / "rust/crates/nrg-ffi/src/lib.rs").read_text(encoding="utf-8")
        self.bridge_cs = (ROOT / "Services/RustCoreBridge.cs").read_text(encoding="utf-8")

    def test_windows_hardware_discovery_and_vendors_in_rust(self):
        self.assertIn("discover_hardware_inventory", self.hw_rs)
        self.assertIn("pnputil.exe", self.hw_rs)
        for v in ["ASUS", "MSI", "GIGABYTE", "ASRock", "AMD", "Intel", "NVIDIA",
                  "Realtek", "Qualcomm", "MediaTek", "Broadcom", "Corsair",
                  "G.SKILL", "Kingston", "TeamGroup"]:
            self.assertIn(v, self.hw_rs)
        self.assertIn("ram_detection_implies_rgb_control", self.hw_rs)

    def test_driver_inventory_and_official_sources_in_rust(self):
        self.assertIn("build_inventory_snapshot", self.intel_rs)
        self.assertIn("OFFICIAL_SOURCES", self.intel_rs)
        self.assertIn("official_sources_to_json", self.intel_rs)

    def test_security_sha256_authenticode_and_zero_install(self):
        self.assertIn("sha256_bytes", self.sec_rs)
        self.assertIn("verify_authenticode_readonly", self.sec_rs)
        self.assertIn("is_trusted_hash_present", self.sec_rs)
        self.assertIn("AUTOMATED_DRIVER_INSTALL_ALLOWED: bool = false", self.sec_rs)
        self.assertNotIn("pnputil /add-driver", self.sec_rs)
        self.assertNotIn("SetupDiInstallDevice", self.sec_rs)

    def test_transport_backup_restore_offline_and_rgb_zero_write(self):
        self.assertIn("DownloadQueueTracker", self.trans_rs)
        self.assertIn("plan_driver_backup", self.trans_rs)
        self.assertIn("export_third_party_drivers", self.trans_rs)
        self.assertIn("evaluate_restore_plan", self.trans_rs)
        self.assertIn("verify_offline_package", self.trans_rs)
        self.assertIn("PendingCapture", self.rgb_rs)
        self.assertIn("DetectedOnly", self.rgb_rs)

    def test_panic_safe_ffi_and_csharp_bridge(self):
        self.assertIn("catch_unwind", self.ffi_rs)
        for sym in [
            "nrg_v18_capabilities",
            "nrg_discover_hardware_json",
            "nrg_scan_driver_inventory_json",
            "nrg_discover_sources_json",
            "nrg_validate_download_request",
            "nrg_verify_offline_package_json",
            "nrg_free_cstr",
        ]:
            self.assertIn(sym, self.ffi_rs)
            self.assertIn(sym, self.bridge_cs)


if __name__ == "__main__":
    unittest.main()
