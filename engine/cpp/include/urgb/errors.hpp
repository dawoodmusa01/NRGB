#pragma once
#include <string>

namespace urgb {

// Typed error codes for every user-visible failure shape. Core code
// reports failures as "[code] Clean English message" via formatError
// so the Win32 app and the Electron backend never string-match Roman
// Urdu (or any prose) to decide what to show. englishReason() below
// is the single shared mapper: it reads the typed code first and
// only falls back to legacy prose matching for error strings that
// predate this module.
enum class ErrorCode {
    None,
    ControllerNotFound,
    IdentityUnverified,
    OwnershipConflict,
    Timeout,
    UnexpectedReply,
    EffectNotVerified,
    NoChannelSelected,
    DeviceNotDetected,
    PlatformError,
    SafeMode,
    ControlHalted,
    InvalidSettings,
    StreamFailed,
    TransportUnavailable,
    Unknown,
};

// Stable machine-readable slug, e.g. "controller-not-found".
const char* errorCodeSlug(ErrorCode code);
// Clean English sentence for the code (no detail appended).
const char* errorCodeMessage(ErrorCode code);
// "[slug] Message" plus " (detail)" when detail is non-empty.
std::string formatError(ErrorCode code, const std::string& detail = "");
// Code carried by a formatted error string; Unknown when absent.
ErrorCode parseErrorCode(const std::string& formatted);

// One honest English sentence for any core error string, typed or
// legacy. Restoration suffixes ("restoration: confirmed" etc.) are
// preserved exactly as before.
std::string englishReason(const std::string& rawError);

}  // namespace urgb
