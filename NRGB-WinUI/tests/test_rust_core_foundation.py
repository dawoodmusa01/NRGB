import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class TestRustCoreFoundation(unittest.TestCase):
    def setUp(self):
        self.cargo = (ROOT / "rust/Cargo.toml").read_text(encoding="utf-8")
        self.ffi_rs = (ROOT / "rust/crates/nrg-ffi/src/lib.rs").read_text(encoding="utf-8")
        self.match_rs = (ROOT / "rust/crates/nrg-driver-matching/src/lib.rs").read_text(encoding="utf-8")
        self.sec_rs = (ROOT / "rust/crates/nrg-security/src/lib.rs").read_text(encoding="utf-8")
        self.rgb_rs = (ROOT / "rust/crates/nrg-rgb-engine/src/lib.rs").read_text(encoding="utf-8")
        self.bridge_cs = (ROOT / "Services/RustCoreBridge.cs").read_text(encoding="utf-8")

    def test_workspace_crates_and_no_noor(self):
        for crate in [
            "nrg-core", "nrg-hardware", "nrg-driver-intelligence",
            "nrg-driver-matching", "nrg-rgb-engine", "nrg-security",
            "nrg-transport", "nrg-ffi",
        ]:
            self.assertIn(crate, self.cargo)
            self.assertTrue((ROOT / "rust/crates" / crate / "src/lib.rs").is_file())
        self.assertNotIn("noor", self.cargo.lower())

    def test_ffi_abi_and_csharp_bridge_parity(self):
        for sym in [
            "nrg_abi_version",
            "nrg_install_allowed",
            "nrg_match_driver",
            "nrg_free_match_output",
        ]:
            self.assertIn(sym, self.ffi_rs)
            self.assertIn(sym, self.bridge_cs)
        self.assertIn("DriverMatchingEngine.Match", self.bridge_cs)
        self.assertIn("ZeroFreeCoTaskMemUTF8", self.bridge_cs)

    def test_rust_security_lock_and_rgb_effects(self):
        self.assertIn("AUTOMATED_DRIVER_INSTALL_ALLOWED: bool = false", self.sec_rs)
        self.assertNotIn("pnputil", self.sec_rs)
        self.assertNotIn("SetupDiInstallDevice", self.sec_rs)
        self.assertIn("CORE_EFFECTS: [&str; 12]", self.rgb_rs)
        self.assertIn("EXTENDED_EFFECTS: [&str; 7]", self.rgb_rs)
        self.assertIn("ExactModelAndRevision", self.match_rs)
        self.assertIn("ExactHardwareId", self.match_rs)
        self.assertIn("ValidCompatibleId", self.match_rs)

    def test_rust_documentation_complete(self):
        for doc in [
            "docs/RUST-ARCHITECTURE.md",
            "docs/RUST-MIGRATION-ROADMAP.md",
            "docs/FFI-CONTRACT.md",
            "docs/RUST-SECURITY.md",
            "docs/RUST-PERFORMANCE.md",
            "docs/WINDOWS-RUST-BUILD.md",
            "docs/MIGRATION-PARITY-REPORT.md",
        ]:
            self.assertTrue((ROOT / doc).is_file(), f"Missing {doc}")


if __name__ == "__main__":
    unittest.main()
