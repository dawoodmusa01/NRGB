import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestV151SecurityAudit(unittest.TestCase):
    def setUp(self):
        self.model = (ROOT / "Models/DriverCenter.cs").read_text(encoding="utf-8")
        self.svc = (ROOT / "Services/DriverCenterServices.cs").read_text(encoding="utf-8")
        self.page_cs = (ROOT / "Pages/DriverCenterPage.xaml.cs").read_text(encoding="utf-8")

    def test_no_execution_policy_bypass_or_driver_store_modification(self):
        services_text = "\n".join(
            p.read_text(encoding="utf-8")
            for p in (ROOT / "Services").glob("*.cs")
        )
        for forbidden in [
            "-ExecutionPolicy Bypass",
            "pnputil /add-driver",
            "pnputil /delete-driver",
            "SetupDiInstallDevice",
            "Invoke-WebRequest",
            "Invoke-Expression",
        ]:
            self.assertNotIn(forbidden, services_text, f"Forbidden command found: {forbidden}")

    def test_authenticode_trust_and_package_integrity_verifier(self):
        for sym in [
            "AuthenticodeTrustStatus", "DriverIntegrityAudit",
            "UntrustedOrRevoked", "CatalogSigned",
        ]:
            self.assertIn(sym, self.model)
        self.assertIn("DriverPackageVerifier", self.svc)
        self.assertIn("VerifyPackageIntegrity", self.svc)
        self.assertIn("SHA256.Create()", self.svc)
        self.assertIn("Signer certificate chain is untrusted or revoked", self.svc)

    def test_read_only_install_unavailable_reported_honestly(self):
        self.assertIn("automated driver installation is not implemented in V1.5.1", self.svc)
        self.assertIn("Installation unavailable — read-only inventory", self.page_cs)


if __name__ == "__main__":
    unittest.main()
