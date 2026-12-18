import unittest
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parent.parent


class TestUniversalDriverCenterV16(unittest.TestCase):
    def setUp(self):
        self.model = (ROOT / "Models/UniversalDriverIntelligence.cs").read_text(encoding="utf-8")
        self.svc = (ROOT / "Services/UniversalDriverServices.cs").read_text(encoding="utf-8")
        self.ctrl = (ROOT / "Services/DriverCenterController.cs").read_text(encoding="utf-8")
        self.page_xaml = (ROOT / "Pages/DriverCenterPage.xaml").read_text(encoding="utf-8")
        self.page_cs = (ROOT / "Pages/DriverCenterPage.xaml.cs").read_text(encoding="utf-8")
        self.v15_svc = (ROOT / "Services/DriverCenterServices.cs").read_text(encoding="utf-8")

    def test_universal_models_and_statuses(self):
        for sym in [
            "UniversalDriverStatus", "DriverMatchBasis", "DriverSourceType",
            "DriverDownloadState", "UniversalHardwareItem", "UniversalHardwareProfile",
            "DriverCatalogEntry", "DriverCatalogSnapshot", "DriverMatchEvidence",
            "DriverPackageCandidate", "DriverDownloadRecord", "DriverBackupItem",
            "DriverBackupManifest", "DriverRestorePlan", "DriverSourceHealthRecord",
            "OfflineHardwareReport", "OfflinePackageImportResult",
        ]:
            self.assertIn(sym, self.model, f"Missing V1.6 model: {sym}")

    def test_universal_services_and_providers(self):
        for sym in [
            "UniversalHardwareDiscoveryService", "DriverMatchingEngine",
            "DriverCatalogService", "MicrosoftDriverDiscoveryProvider",
            "OfficialOemSourceProvider", "DriverSourceHealthService",
            "DriverPackageResolver", "DriverCacheManager", "DriverDownloadManager",
            "DriverBackupService", "DriverRestoreService", "DriverRecoveryManager",
            "OfflineDriverAssistant", "UniversalDriverIntelligenceService",
        ]:
            self.assertIn(sym, self.svc, f"Missing V1.6 service: {sym}")

    def test_strict_download_and_archive_protections(self):
        self.assertIn("IsOfficialSourceUrl", self.svc)
        self.assertIn("SafePath.ResolveWithinFolder", self.svc)
        self.assertIn("ValidateZipArchiveEntries", self.svc)
        self.assertIn("IsHtmlErrorPage", self.svc)
        self.assertIn("Duplicate download prevented", self.svc)
        self.assertIn("SemaphoreSlim(2, 2)", self.svc)

    def test_catalog_rollback_and_signature_protection(self):
        self.assertIn("Catalog rollback rejected", self.svc)
        self.assertIn("Catalog signature missing", self.svc)
        self.assertIn("TryApplyRemoteCatalog", self.svc)

    def test_backup_restore_offline_and_install_lock(self):
        self.assertIn("pnputil.exe", self.svc)
        self.assertIn("/export-driver", self.svc)
        self.assertNotIn("/add-driver", self.svc)
        self.assertNotIn("SetupDiInstallDevice", self.svc)
        self.assertIn("Automated driver restore/installation is disabled in V1.6", self.svc)
        self.assertIn("automated driver installation is not implemented in V1.5.1", self.v15_svc)
        self.assertIn("VerifyImportedPackage", self.svc)

    def test_driver_center_ui_sections_and_handlers(self):
        ET.fromstring(self.page_xaml)
        for name in [
            "DiscoverDrivers_Click", "RefreshSources_Click", "OpenOfficialSupport_Click",
            "DownloadSelected_Click", "CancelDownload_Click", "CreateBackup_Click",
            "VerifyBackup_Click", "ExportHardwareReport_Click", "VerifyPackage_Click",
            "ImportOfflinePackage_Click",
        ]:
            self.assertIn(name, self.page_cs, f"Missing UI handler: {name}")

    def test_v16_documentation_complete(self):
        for doc in [
            "docs/UNIVERSAL-DRIVER-INTELLIGENCE.md",
            "docs/DRIVER-ACQUISITION.md",
            "docs/DRIVER-SOURCE-ARCHITECTURE.md",
            "docs/DRIVER-BACKUP-RESTORE.md",
            "docs/OFFLINE-DRIVER-ASSISTANT.md",
            "docs/DRIVER-SECURITY-PROTOCOLS.md",
            "docs/DRIVER-MATCHING-ENGINE.md",
        ]:
            self.assertTrue((ROOT / doc).is_file(), f"Missing V1.6 doc: {doc}")


if __name__ == "__main__":
    unittest.main()
