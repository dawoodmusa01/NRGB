//! Authoritative safety policy for the staged Rust Neuro Engine.
//! Single source of truth mirroring the C++ engine rules:
//! - Only ASUS TUF GAMING B850M-E WIFI (0x0B05:0x19AF) ARGB headers are VERIFIED.
//! - RAM/SPD and GPU writes are BLOCKED (zero write).
//! - Bloody MS68 and Glorious Model O are PENDING CAPTURE (zero write).
//! - No guessed packets, no automated driver installation, exact identity required.

pub const VERIFIED_MB_ID: &str = "asus-board-lighting-0b05-19af";
pub const VERIFIED_MB_VID: u16 = 0x0B05;
pub const VERIFIED_MB_PID: u16 = 0x19AF;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum WriteDecision {
    Allowed,
    BlockedRam,
    BlockedGpu,
    PendingCapturePeripheral,
    UnknownChannel,
}

pub fn check_channel_write(channel: &str) -> WriteDecision {
    let c = channel.trim().to_ascii_lowercase();
    if c.contains("ram") || c.contains("spd") || c.contains("dimm") {
        return WriteDecision::BlockedRam;
    }
    if c.contains("gpu") || c.contains("vga") {
        return WriteDecision::BlockedGpu;
    }
    if c.contains("mouse") || c.contains("keyboard") || c.contains("peripheral")
        || c.contains("bloody") || c.contains("glorious")
    {
        return WriteDecision::PendingCapturePeripheral;
    }
    if c == "motherboard" || c == "argb1" || c == "argb2" || c == "argb3"
        || c.starts_with("argb-") || c.starts_with("asus-board-lighting")
    {
        return WriteDecision::Allowed;
    }
    WriteDecision::UnknownChannel
}

pub fn is_channel_allowed(channel: &str) -> bool {
    check_channel_write(channel) == WriteDecision::Allowed
}
