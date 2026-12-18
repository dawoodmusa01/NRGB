import unittest
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parent.parent


class TestDriverCenterV15(unittest.TestCase):
    def setUp(self):
        self.model = (ROOT / "Models/DriverCenter.cs").read_text(encoding="utf-8")
        self.svc = (ROOT / "Services/DriverCenterServices.cs").read_text(encoding="utf-8")
        self.ctrl = (ROOT / "Services/DriverCenterController.cs").read_text(encoding="utf-8")
        self.page_xaml = (ROOT / "Pages/DriverCenterPage.xaml").read_text(encoding="utf-8")
        self.page_cs = (ROOT / "Pages/DriverCenterPage.xaml.cs").read_text(encoding="utf-8")
        self.app_ctrl = (ROOT / "Services/AppController.cs").read_text(encoding="utf-8")
        self.main_xaml = (ROOT / "MainWindow.xaml").read_text(encoding="utf-8")
        self.main_cs = (ROOT / "MainWindow.xaml.cs").read_text(encoding="utf-8")

    def test_required_v15_types_present(self):
        for symbol in [
            "DriverRecord", "DriverVersionInfo", "DriverPackageMetadata",
            "DriverProvider", "DriverCategory", "DriverSignatureStatus",
            "DriverCompatibilityStatus", "MotherboardCompatibilityDatabase",
            "DriverSourceRegistry", "DriverDiagnosticsReport",
        ]:
            self.assertIn(symbol, self.model, f"Missing model symbol: {symbol}")

        for symbol in [
            "DriverInventoryService", "DriverDetectionService",
            "DriverVersionService", "DriverDependencyResolver",
            "DriverCompatibilityAnalyzer", "DriverUpdatePolicy",
            "DriverDiagnosticsService",
        ]:
            self.assertIn(symbol, self.svc, f"Missing service symbol: {symbol}")

        self.assertIn("DriverCenterController", self.ctrl)

    def test_windows_pnp_inventory_and_generic_distinction(self):
        self.assertIn("Win32_PnPSignedDriver", self.svc)
        self.assertIn("Win32_BaseBoard", self.svc)
        self.assertIn("Win32_OperatingSystem", self.svc)
        self.assertIn("ParsePnpJson", self.svc)
        self.assertIn("IsMicrosoftGenericProvider", self.svc)
        self.assertIn("UnauthorizedAccessException", self.svc)
        self.assertIn("zero drivers fabricated", self.svc)

    def test_motherboard_chipset_database_and_revision_matching(self):
        for brand in ["ASUS", "MSI", "GIGABYTE", "ASRock"]:
            self.assertIn(f'Manufacturer: "{brand}"', self.model)
        self.assertIn("TUF GAMING B850M-E WIFI", self.model)
        self.assertIn("AMD AM5", self.model)
        self.assertIn("AMD AM4", self.model)
        self.assertIn("Intel LGA1700", self.model)
        self.assertIn("RevisionMatched", self.model)

    def test_multi_brand_source_registry_and_security(self):
        for brand in [
            "ASUS", "MSI", "GIGABYTE", "ASRock", "Corsair",
            "G.SKILL", "Kingston", "TeamGroup", "Intel", "AMD", "NVIDIA",
        ]:
            self.assertIn(f'"{brand}"', self.model)
        self.assertIn("IsOfficialSourceUrl", self.model)
        self.assertIn("SOURCE NOT VERIFIED", self.model)
        self.assertIn("DriverSignatureStatus.Unsigned", self.svc)
        self.assertIn("DriverSignatureStatus.TamperedOrInvalid", self.svc)
        self.assertIn("EvaluateOptInUpdate", self.svc)
        self.assertIn("ReadOnlyScanIdentifyCompareExplainReport", self.svc)

    def test_cancellation_duplicate_scan_prevention_and_cache_invalidation(self):
        self.assertIn("SemaphoreSlim", self.ctrl)
        self.assertIn("CancelScan()", self.ctrl)
        self.assertIn("Duplicate concurrent driver scan prevented", self.ctrl)
        self.assertIn("DriverCenterController.InvalidateCache()", self.app_ctrl)

    def test_privacy_redaction_and_safe_export(self):
        self.assertIn("ToRedactedText()", self.model)
        self.assertIn("DiagnosticsLog.Redact", self.model)
        self.assertIn("SafePath.ResolveWithinFolder", self.svc)
        self.assertIn("AtomicFileStore.WriteTextAtomicAsync", self.svc)

    def test_driver_center_ui_and_navigation_valid_xaml(self):
        ET.fromstring(self.page_xaml)
        self.assertIn("DriverCenterPage", self.main_cs)
        self.assertIn("NavDriverCenter", self.main_xaml)
        self.assertIn("TopNavDriverCenter", self.main_xaml)
        for text in [
            "Driver Center overview", "Motherboard &amp; chipset",
            "Device inventory", "Official manufacturer sources",
            "Diagnostics &amp; update history",
        ]:
            self.assertIn(text, self.page_xaml)

    def test_v15_documentation_files_present(self):
        for doc in [
            "docs/DRIVER-CENTER.md",
            "docs/DRIVER-SOURCE-REGISTRY.md",
            "docs/DRIVER-SECURITY.md",
            "docs/DRIVER-COMPATIBILITY.md",
            "docs/WINDOWS-VERIFICATION.md",
        ]:
            self.assertTrue((ROOT / doc).is_file(), f"Missing doc: {doc}")


if __name__ == "__main__":
    unittest.main()
