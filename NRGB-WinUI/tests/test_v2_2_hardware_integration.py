import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestV22HardwareIntegration(unittest.TestCase):
    def setUp(self):
        self.reg_rs = (ROOT / "rust/crates/nrg-hardware/src/capability_registry.rs").read_text(encoding="utf-8")
        self.ev_rs = (ROOT / "rust/crates/nrg-hardware/src/evidence.rs").read_text(encoding="utf-8")
        self.hw_rs = (ROOT / "rust/crates/nrg-hardware/src/lib.rs").read_text(encoding="utf-8")
        self.gw_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/gateway.rs").read_text(encoding="utf-8")
        self.ffi_rs = (ROOT / "rust/crates/nrg-ffi/src/lib.rs").read_text(encoding="utf-8")
        self.bridge_cs = (ROOT / "Services/RustCoreBridge.cs").read_text(encoding="utf-8")
        self.compat_xaml = (ROOT / "Pages/CompatibilityPage.xaml").read_text(encoding="utf-8")
        self.compat_cs = (ROOT / "Pages/CompatibilityPage.xaml.cs").read_text(encoding="utf-8")

    def test_v22_registry_asus_b850m_and_eight_manufacturers(self):
        self.assertIn("TUF GAMING B850M-E WIFI", self.reg_rs)
        self.assertIn("PENDING CAPTURE", self.reg_rs)
        for brand in ["ASUS", "MSI", "GIGABYTE", "ASRock", "Corsair", "G.SKILL", "Kingston", "TeamGroup"]:
            self.assertIn(f'manufacturer: "{brand}"', self.reg_rs)
        self.assertIn("ram_detection_implies_rgb_control", self.hw_rs)
        self.assertIn("MAX_DISCOVERY_DEVICES: usize = 512", self.hw_rs)

    def test_v22_evidence_non_promotion_and_gateway_gates(self):
        self.assertIn("EvidenceLedger", self.ev_rs)
        self.assertIn("OfficialDocumentation", self.ev_rs)
        self.assertIn("SafeRgbOperationGateway", self.gw_rs)
        for op in ["Discover", "Inspect", "Preview", "ReadState", "SetColor", "SetBrightness", "SetEffect", "StartSynchronization", "StopSynchronization"]:
            self.assertIn(op, self.gw_rs)
        for gate in ["DeviceIdentityVerification", "OperationSafetyCheck", "CapabilityVerification", "ProtocolVerification", "ConflictGuard", "ExclusiveSessionValidation", "OwnerAuthorization", "CancellationCheck"]:
            self.assertIn(gate, self.gw_rs)

    def test_v22_ffi_ui_and_docs(self):
        for sym in ["nrg_v22_capabilities", "nrg_hardware_capability_registry_json", "nrg_manufacturer_profiles_json", "nrg_authorize_rgb_operation_json"]:
            self.assertIn(sym, self.ffi_rs)
            self.assertIn(sym, self.bridge_cs)
        self.assertIn("CapabilityRegistryCard", self.compat_xaml)
        self.assertIn("RefreshCapabilityRegistry", self.compat_cs)
        for doc in [
            "docs/HARDWARE-CAPABILITY-REGISTRY.md",
            "docs/ASUS-B850M-E-WIFI-CAPABILITY-REPORT.md",
            "docs/MANUFACTURER-COMPATIBILITY-MATRIX.md",
            "docs/HARDWARE-EVIDENCE-MODEL.md",
            "docs/RGB-OPERATION-AUTHORIZATION.md",
            "docs/RGB-DEVICE-SESSION-MANAGEMENT.md",
            "docs/WINDOWS-HARDWARE-DISCOVERY.md",
            "docs/V2.2-TEST-REPORT.md",
            "docs/V2.2-SECURITY-AUDIT.md",
        ]:
            self.assertTrue((ROOT / doc).is_file(), f"Missing {doc}")


if __name__ == "__main__":
    unittest.main()
