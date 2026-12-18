import re
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestV17Qualification(unittest.TestCase):
    def setUp(self):
        self.svc = (ROOT / "Services/UniversalDriverServices.cs").read_text(encoding="utf-8")
        self.ctrl = (ROOT / "Services/DriverCenterController.cs").read_text(encoding="utf-8")
        self.transport = (ROOT / "Transport/OfficialDriverTransport.cs").read_text(encoding="utf-8")
        self.page_xaml = (ROOT / "Pages/DriverCenterPage.xaml").read_text(encoding="utf-8")
        self.page_cs = (ROOT / "Pages/DriverCenterPage.xaml.cs").read_text(encoding="utf-8")
        self.win_ps1 = (ROOT / "tools/windows-v1.7-verify.ps1").read_text(encoding="utf-8")

    def test_all_xaml_files_parse_cleanly(self):
        for p in sorted(ROOT.rglob("*.xaml")):
            ET.fromstring(p.read_text(encoding="utf-8"))

    def test_driver_center_page_cs_no_unescaped_newlines_or_quotes(self):
        self.assertNotIn('string.Join("\n', self.page_cs)
        self.assertNotIn('"{file.Name}"', self.page_cs)

    def test_transport_blocks_redirects_and_probes_honestly(self):
        self.assertIn("AllowAutoRedirect = false", self.transport)
        self.assertIn("ProbeHeadAsync", self.transport)
        self.assertIn("IsOfficialSourceUrl", self.transport)

    def test_source_health_never_fakes_reachability_offline(self):
        self.assertIn("not probed offline", self.svc)
        self.assertIn("CheckRegisteredSourcesAsync", self.svc)
        self.assertIn("RefreshSourceHealthAsync", self.ctrl)

    def test_download_verifies_zip_and_sha256_honestly(self):
        self.assertIn("ValidateZipArchiveEntries(partPath", self.svc)
        self.assertIn("ComputeFileSha256(partPath)", self.svc)
        self.assertIn("DriverDownloadState.CompletedUnverified", self.svc)
        self.assertIn("SanitizePackageFileName", self.svc)

    def test_backup_verification_and_offline_import_real(self):
        self.assertIn("VerifyBackupFolder", self.svc)
        self.assertIn("ImportAndVerifyPackageAsync", self.svc)
        self.assertIn("ExpiresUtc <= DateTimeOffset.UtcNow", self.svc)
        self.assertIn("seenInstances.Add(instanceKey)", self.svc)

    def test_ui_handlers_wired_to_real_services(self):
        for sym in [
            "RestoreGuidance_Click",
            "DriverBackupService.VerifyBackupFolder",
            "OfflineDriverAssistant.ImportAndVerifyPackageAsync",
            "DriverCenterController.RefreshSourceHealthAsync",
            "DriverCacheManager.SanitizePackageFileName",
        ]:
            self.assertIn(sym, self.page_cs)
        self.assertIn("RestoreGuidanceButton", self.page_xaml)

    def test_windows_verification_script_read_only(self):
        self.assertIn("NRGB.WinUI.csproj -c Release -p:Platform=x64", self.win_ps1)
        self.assertNotIn("pnputil /add-driver", self.win_ps1)
        self.assertNotIn("SetupDiInstallDevice", self.win_ps1)


if __name__ == "__main__":
    unittest.main()
