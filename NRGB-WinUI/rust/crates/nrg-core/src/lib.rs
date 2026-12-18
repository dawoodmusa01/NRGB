use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, OnceLock};

pub const NRG_CORE_VERSION: &str = "0.1.0-v1.8";
const MAX_LOG_ENTRIES: usize = 512;

#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum NrgErrorCode {
    Ok = 0,
    InvalidArgument = 1,
    NullPointer = 2,
    Utf8Error = 3,
    PathTraversalBlocked = 4,
    UrlNotAllowlisted = 5,
    Cancelled = 6,
    BufferTooSmall = 7,
    PolicyBlocked = 8,
    UnsupportedOnHost = 9,
    IoError = 10,
    PanicCaught = 11,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum LogSeverity {
    Info,
    Warning,
    Error,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LogEntry {
    pub severity: LogSeverity,
    pub category: String,
    pub message: String,
}

static LOG_BUFFER: OnceLock<Mutex<Vec<LogEntry>>> = OnceLock::new();

pub fn redact_sensitive(input: &str) -> String {
    let mut out = input.to_owned();
    if let Ok(user) = std::env::var("USERNAME").or_else(|_| std::env::var("USER")) {
        if !user.trim().is_empty() {
            out = out.replace(&user, "<user>");
        }
    }
    out
}

pub fn log_event(severity: LogSeverity, category: &str, message: &str) {
    let buf = LOG_BUFFER.get_or_init(|| Mutex::new(Vec::with_capacity(64)));
    if let Ok(mut guard) = buf.lock() {
        if guard.len() >= MAX_LOG_ENTRIES {
            guard.remove(0);
        }
        guard.push(LogEntry {
            severity,
            category: category.to_owned(),
            message: redact_sensitive(message),
        });
    }
}

pub fn recent_logs() -> Vec<LogEntry> {
    LOG_BUFFER
        .get_or_init(|| Mutex::new(Vec::new()))
        .lock()
        .map(|g| g.clone())
        .unwrap_or_default()
}

pub fn json_escape(s: &str) -> String {
    let mut out = String::with_capacity(s.len() + 4);
    for ch in s.chars() {
        match ch {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if (c as u32) < 0x20 => out.push(' '),
            c => out.push(c),
        }
    }
    out
}

#[derive(Debug, Clone, Default)]
pub struct CancelToken {
    cancelled: Arc<AtomicBool>,
}

impl CancelToken {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn cancel(&self) {
        self.cancelled.store(true, Ordering::SeqCst);
    }

    pub fn is_cancelled(&self) -> bool {
        self.cancelled.load(Ordering::SeqCst)
    }
}

/// Validates a relative filename without path traversal, separators, or Windows reserved names.
pub fn is_safe_filename(name: &str) -> bool {
    let trimmed = name.trim();
    if trimmed.is_empty() || trimmed.len() > 64 {
        return false;
    }
    if trimmed == "." || trimmed == ".." || trimmed.starts_with('.') || trimmed.contains("..") {
        return false;
    }
    if trimmed
        .chars()
        .any(|c| matches!(c, '/' | '\\' | ':' | '*' | '?' | '"' | '<' | '>' | '|'))
    {
        return false;
    }
    let stem = trimmed.split('.').next().unwrap_or("");
    !matches!(
        stem.to_ascii_uppercase().as_str(),
        "CON" | "PRN" | "AUX" | "NUL" | "COM1" | "COM2" | "COM3" | "COM4" | "LPT1" | "LPT2"
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn cancel_token_and_logging_work() {
        let tok = CancelToken::new();
        assert!(!tok.is_cancelled());
        tok.cancel();
        assert!(tok.is_cancelled());
        log_event(LogSeverity::Info, "core-test", "initialized");
        assert!(!recent_logs().is_empty());
    }

    #[test]
    fn safe_filename_rejects_traversal_and_reserved() {
        assert!(!is_safe_filename("../evil.zip"));
        assert!(!is_safe_filename("a/b.zip"));
        assert!(!is_safe_filename("CON"));
        assert!(!is_safe_filename("..hidden"));
        assert!(is_safe_filename("asus-b850m-chipset.zip"));
    }
}
