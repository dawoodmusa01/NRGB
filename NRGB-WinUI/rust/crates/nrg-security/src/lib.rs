use std::fs::File;
use std::io::Read;
use std::path::Path;

pub const AUTOMATED_DRIVER_INSTALL_ALLOWED: bool = false;

pub const OFFICIAL_DOMAIN_ALLOWLIST: [&str; 21] = [
    "www.asus.com",
    "dlcdnets.asus.com",
    "www.msi.com",
    "download.msi.com",
    "www.gigabyte.com",
    "download.gigabyte.com",
    "www.asrock.com",
    "download.asrock.com",
    "www.amd.com",
    "drivers.amd.com",
    "www.intel.com",
    "downloadmirror.intel.com",
    "www.nvidia.com",
    "www.realtek.com",
    "www.qualcomm.com",
    "www.mediatek.com",
    "www.broadcom.com",
    "www.corsair.com",
    "www.gskill.com",
    "www.kingston.com",
    "www.catalog.update.microsoft.com",
];

pub fn is_official_https_url(url: &str) -> bool {
    let trimmed = url.trim();
    if !trimmed.starts_with("https://") {
        return false;
    }
    let after_scheme = &trimmed["https://".len()..];
    let host_port = after_scheme.split('/').next().unwrap_or("");
    let host = host_port.split(':').next().unwrap_or("");
    if host.is_empty() || host.contains('@') {
        return false;
    }
    OFFICIAL_DOMAIN_ALLOWLIST
        .iter()
        .any(|allowed| host.eq_ignore_ascii_case(allowed))
}

pub fn is_html_error_page(header: &[u8]) -> bool {
    let prefix = &header[..header.len().min(256)];
    let text = String::from_utf8_lossy(prefix);
    let trimmed = text.trim_start().to_ascii_lowercase();
    trimmed.starts_with("<!doctype html") || trimmed.starts_with("<html")
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct InstallPolicyDecision {
    pub allowed: bool,
    pub reason: &'static str,
}

/// Strict V1.5.1/V1.6/V1.7/V1.8 security lock: automated driver installation is always disabled.
pub fn evaluate_install_policy() -> InstallPolicyDecision {
    InstallPolicyDecision {
        allowed: AUTOMATED_DRIVER_INSTALL_ALLOWED,
        reason: "Automated driver installation is disabled; packages are download-and-verify only.",
    }
}

/// Pure-Rust FIPS 180-4 SHA-256 implementation (zero external crate dependencies).
pub fn sha256_bytes(data: &[u8]) -> [u8; 32] {
    const K: [u32; 64] = [
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    ];
    let mut h: [u32; 8] = [
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
    ];

    let bit_len = (data.len() as u64).wrapping_mul(8);
    let mut msg = data.to_vec();
    msg.push(0x80);
    while (msg.len() % 64) != 56 {
        msg.push(0);
    }
    msg.extend_from_slice(&bit_len.to_be_bytes());

    for chunk in msg.chunks_exact(64) {
        let mut w = [0u32; 64];
        for i in 0..16 {
            w[i] = u32::from_be_bytes([chunk[4 * i], chunk[4 * i + 1], chunk[4 * i + 2], chunk[4 * i + 3]]);
        }
        for i in 16..64 {
            let s0 = w[i - 15].rotate_right(7) ^ w[i - 15].rotate_right(18) ^ (w[i - 15] >> 3);
            let s1 = w[i - 2].rotate_right(17) ^ w[i - 2].rotate_right(19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16].wrapping_add(s0).wrapping_add(w[i - 7]).wrapping_add(s1);
        }
        let [mut a, mut b, mut c, mut d, mut e, mut f, mut g, mut hh] = h;
        for i in 0..64 {
            let s1 = e.rotate_right(6) ^ e.rotate_right(11) ^ e.rotate_right(25);
            let ch = (e & f) ^ ((!e) & g);
            let temp1 = hh.wrapping_add(s1).wrapping_add(ch).wrapping_add(K[i]).wrapping_add(w[i]);
            let s0 = a.rotate_right(2) ^ a.rotate_right(13) ^ a.rotate_right(22);
            let maj = (a & b) ^ (a & c) ^ (b & c);
            let temp2 = s0.wrapping_add(maj);
            hh = g;
            g = f;
            f = e;
            e = d.wrapping_add(temp1);
            d = c;
            c = b;
            b = a;
            a = temp1.wrapping_add(temp2);
        }
        h[0] = h[0].wrapping_add(a);
        h[1] = h[1].wrapping_add(b);
        h[2] = h[2].wrapping_add(c);
        h[3] = h[3].wrapping_add(d);
        h[4] = h[4].wrapping_add(e);
        h[5] = h[5].wrapping_add(f);
        h[6] = h[6].wrapping_add(g);
        h[7] = h[7].wrapping_add(hh);
    }

    let mut out = [0u8; 32];
    for (i, word) in h.iter().enumerate() {
        out[4 * i..4 * i + 4].copy_from_slice(&word.to_be_bytes());
    }
    out
}

pub fn sha256_hex(data: &[u8]) -> String {
    let digest = sha256_bytes(data);
    let mut s = String::with_capacity(64);
    for b in digest {
        use std::fmt::Write;
        let _ = write!(&mut s, "{b:02x}");
    }
    s
}

pub fn compute_file_sha256(path: &Path) -> Result<String, std::io::Error> {
    let mut file = File::open(path)?;
    let mut buf = Vec::new();
    file.read_to_end(&mut buf)?;
    Ok(sha256_hex(&buf))
}

/// Calculating SHA-256 alone is never proof of authenticity; an independent trusted hash
/// (and Windows Authenticode verification) is required.
pub fn is_trusted_hash_present(expected_sha256: Option<&str>) -> bool {
    expected_sha256
        .map(|s| s.trim().len() == 64 && s.trim().chars().all(|c| c.is_ascii_hexdigit()))
        .unwrap_or(false)
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum AuthenticodeStatus {
    Verified,
    InvalidOrUntrusted,
    NotVerifiedOnHost,
}

pub fn verify_authenticode_readonly(path: &Path) -> AuthenticodeStatus {
    #[cfg(windows)]
    {
        let out = std::process::Command::new("certutil.exe")
            .arg("-verify")
            .arg(path)
            .output();
        match out {
            Ok(o) if o.status.success() => AuthenticodeStatus::Verified,
            Ok(_) => AuthenticodeStatus::InvalidOrUntrusted,
            Err(_) => AuthenticodeStatus::NotVerifiedOnHost,
        }
    }
    #[cfg(not(windows))]
    {
        let _ = path;
        AuthenticodeStatus::NotVerifiedOnHost
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn enforces_install_lock_and_https_allowlist() {
        assert!(!evaluate_install_policy().allowed);
        assert!(is_official_https_url("https://www.asus.com/support/"));
        assert!(!is_official_https_url("http://www.asus.com/support/"));
        assert!(!is_official_https_url("https://evil.example.com/driver.zip"));
        assert!(is_html_error_page(b"<!DOCTYPE html><html>404</html>"));
    }

    #[test]
    fn sha256_matches_nist_abc_vector() {
        assert_eq!(
            sha256_hex(b"abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
        );
    }
}
