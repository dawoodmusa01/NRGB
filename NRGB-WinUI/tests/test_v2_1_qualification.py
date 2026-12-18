import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestV21Qualification(unittest.TestCase):
    def setUp(self):
        self.ps1 = (ROOT / "tools/windows-v2.1-qualify.ps1").read_text(encoding="utf-8")
        self.win_doc = (ROOT / "docs/WINDOWS-VERIFICATION.md").read_text(encoding="utf-8")
        self.cons_doc = (ROOT / "docs/RUST-BACKEND-CONSOLIDATION.md").read_text(encoding="utf-8")
        self.perf_doc = (ROOT / "docs/RUST-PERFORMANCE.md").read_text(encoding="utf-8")
        self.sec_rs = (ROOT / "rust/crates/nrg-security/src/lib.rs").read_text(encoding="utf-8")
        self.bridge_cs = (ROOT / "Services/RustCoreBridge.cs").read_text(encoding="utf-8")

    def test_v21_qualification_script_read_only_and_complete(self):
        for needle in [
            "cargo fmt --all -- --check",
            "cargo clippy --workspace --all-targets -- -D warnings",
            "cargo test --workspace",
            "cargo build --release --target x86_64-pc-windows-msvc -p nrg-ffi",
            "dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64",
            "nrg_ffi.dll beside NRGB.exe",
            "Win32_PnPSignedDriver",
            "AUTOMATED_DRIVER_INSTALL_ALLOWED = false",
        ]:
            self.assertIn(needle, self.ps1)
        for forbidden in ["pnputil /add-driver", "pnputil /delete-driver", "SetupDi", "ExecutionPolicy Bypass"]:
            self.assertNotIn(forbidden, self.ps1)

    def test_v21_security_lock_and_csharp_fallbacks_retained(self):
        self.assertIn("AUTOMATED_DRIVER_INSTALL_ALLOWED: bool = false", self.sec_rs)
        self.assertIn("DriverMatchingEngine.Match", self.bridge_cs)
        self.assertIn("DriverDownloadManager.ValidateDownloadRequest", self.bridge_cs)

    def test_v21_docs_honest_statuses(self):
        self.assertIn("V2.1 Windows Native Integration & Release Qualification", self.win_doc)
        self.assertIn("tools/windows-v2.1-qualify.ps1", self.win_doc)
        self.assertIn("BLOCKED", self.win_doc)
        self.assertIn("NOT VERIFIED", self.win_doc)
        self.assertIn("V2.1 Qualification Status", self.cons_doc)
        self.assertIn("RETAIN", self.cons_doc)
        self.assertIn("V2.1 Benchmark Qualification Status", self.perf_doc)
        self.assertIn("NOT RUN", self.perf_doc)


if __name__ == "__main__":
    unittest.main()
