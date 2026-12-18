import re
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestRustFfiAuditV18(unittest.TestCase):
    def setUp(self):
        self.bridge = (ROOT / "Services/RustCoreBridge.cs").read_text(encoding="utf-8")
        self.svc = (ROOT / "Services/UniversalDriverServices.cs").read_text(encoding="utf-8")
        self.ctrl = (ROOT / "Services/DriverCenterController.cs").read_text(encoding="utf-8")
        self.csproj = (ROOT / "NRGB.WinUI.csproj").read_text(encoding="utf-8")
        self.match_rs = (ROOT / "rust/crates/nrg-driver-matching/src/lib.rs").read_text(encoding="utf-8")
        self.ffi_rs = (ROOT / "rust/crates/nrg-ffi/src/lib.rs").read_text(encoding="utf-8")

    def test_issue1_rust_bridge_wired_into_real_app_paths(self):
        self.assertIn("RustCoreBridge.MatchWithFallback", self.svc)
        self.assertGreaterEqual(self.svc.count("RustCoreBridge.MatchWithFallback"), 2)
        self.assertIn("RustCoreBridge.ValidateDownloadRequestWithFallback", self.ctrl)
        self.assertIn("DriverMatchingEngine.Match", self.bridge)

    def test_issue2_no_direct_enum_casts_and_all_values_mapped(self):
        self.assertNotIn("(DriverMatchBasis)output.Basis", self.bridge)
        self.assertNotIn("(UniversalDriverStatus)output.Status", self.bridge)
        self.assertNotIn("(int)device.Category", self.bridge)
        self.assertNotIn("(int)package.SignatureStatus", self.bridge)

        # Verify all Rust DriverMatchBasis variants (0..=5) are mapped
        for pair in [
            "0 => DriverMatchBasis.NoMatch",
            "1 => DriverMatchBasis.ExactModelAndRevision",
            "2 => DriverMatchBasis.ExactHardwareId",
            "3 => DriverMatchBasis.ValidCompatibleId",
            "4 => DriverMatchBasis.VerifiedVendorPackage",
            "5 => DriverMatchBasis.NoMatch",
        ]:
            self.assertIn(pair, self.bridge)

        # Verify all Rust UniversalDriverStatus variants (0..=7) are mapped
        for pair in [
            "0 => UniversalDriverStatus.UpToDate",
            "1 => UniversalDriverStatus.UpdateAvailable",
            "2 => UniversalDriverStatus.VendorDriverAvailable",
            "3 => UniversalDriverStatus.ManualRequired",
            "4 => UniversalDriverStatus.NotVerified",
            "5 => UniversalDriverStatus.Unsupported",
            "6 => UniversalDriverStatus.Blocked",
            "7 => UniversalDriverStatus.ManualRequired",
        ]:
            self.assertIn(pair, self.bridge)

        # Verify all C# DriverCategory & DriverSignatureStatus variants are mapped
        for cat in [
            "DriverCategory.MotherboardChipset => 0",
            "DriverCategory.Gpu => 1",
            "DriverCategory.NetworkWifi or DriverCategory.Bluetooth => 2",
            "DriverCategory.Audio => 3",
            "DriverCategory.UsbController => 5",
            "DriverCategory.RamRgbDependency => 6",
            "DriverCategory.Peripheral => 7",
        ]:
            self.assertIn(cat, self.bridge)
        for sig in [
            "DriverSignatureStatus.ValidSigned => 0",
            "DriverSignatureStatus.Unsigned => 1",
            "DriverSignatureStatus.TamperedOrInvalid => 2",
        ]:
            self.assertIn(sig, self.bridge)

        # Cross-check Rust discriminants match expectations
        self.assertIn("NoMatch = 0", self.match_rs)
        self.assertIn("Blocked = 6", self.match_rs)
        self.assertIn("1 => DeviceCategory::Gpu", self.ffi_rs)

    def test_issue3_csproj_copies_nrg_ffi_dll_on_build_and_publish(self):
        ET.fromstring(self.csproj)
        self.assertIn("nrg_ffi.dll", self.csproj)
        self.assertIn("CopyRustFfiNativeDll", self.csproj)
        self.assertIn("DestinationFolder=\"$(OutDir)\"", self.csproj)
        self.assertIn("DestinationFolder=\"$(PublishDir)\"", self.csproj)


if __name__ == "__main__":
    unittest.main()
