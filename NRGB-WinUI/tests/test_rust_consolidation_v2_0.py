import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestRustConsolidationV20(unittest.TestCase):
    def setUp(self):
        self.intel_rs = (ROOT / "rust/crates/nrg-driver-intelligence/src/lib.rs").read_text(encoding="utf-8")
        self.trans_rs = (ROOT / "rust/crates/nrg-transport/src/lib.rs").read_text(encoding="utf-8")
        self.ffi_rs = (ROOT / "rust/crates/nrg-ffi/src/lib.rs").read_text(encoding="utf-8")
        self.bridge_cs = (ROOT / "Services/RustCoreBridge.cs").read_text(encoding="utf-8")
        self.doc = (ROOT / "docs/RUST-BACKEND-CONSOLIDATION.md").read_text(encoding="utf-8")

    def test_v20_driver_intelligence_and_transport_services(self):
        for sym in [
            "analyze_compatibility",
            "resolve_dependencies",
            "build_redacted_diagnostics",
            "DriverCenterCoordinator",
        ]:
            self.assertIn(sym, self.intel_rs)
        self.assertIn("validate_zip_local_entries", self.trans_rs)
        self.assertIn("build_offline_hardware_report_json", self.trans_rs)

    def test_v20_ffi_and_csharp_bridge(self):
        for sym in [
            "nrg_v20_capabilities",
            "nrg_driver_center_status_json",
            "nrg_diagnostics_report_json",
            "nrg_validate_zip_file_json",
        ]:
            self.assertIn(sym, self.ffi_rs)
            self.assertIn(sym, self.bridge_cs)

    def test_consolidation_matrix_honest_statuses(self):
        for status in ["PASS", "BLOCKED", "NOT RUN", "NOT VERIFIED", "PENDING", "C# FALLBACK"]:
            self.assertIn(status, self.doc)
        self.assertIn("SingleInstance.cs", self.doc)
        self.assertIn("DriverMatchingEngine", self.doc)
        self.assertIn("CrossBrandSyncEngine", self.doc)


if __name__ == "__main__":
    unittest.main()
