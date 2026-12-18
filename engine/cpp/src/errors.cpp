#include "urgb/errors.hpp"

#include <algorithm>
#include <cctype>

namespace urgb {
namespace {

std::string lowerOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}
bool contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

struct CodeInfo {
    ErrorCode code;
    const char* slug;
    const char* message;
};
constexpr CodeInfo kCodes[] = {
    {ErrorCode::None, "none", ""},
    {ErrorCode::ControllerNotFound, "controller-not-found",
     "The motherboard RGB controller was not found."},
    {ErrorCode::IdentityUnverified, "identity-unverified",
     "The controller identity could not be verified, so no command "
     "was sent."},
    {ErrorCode::OwnershipConflict, "ownership-conflict",
     "Another program may be controlling the lighting (ownership "
     "conflict). N/RGB will not fight it for control."},
    {ErrorCode::Timeout, "timeout",
     "The controller did not reply in time."},
    {ErrorCode::UnexpectedReply, "unexpected-reply",
     "The controller gave an unexpected reply, so its identity is "
     "not certain."},
    {ErrorCode::EffectNotVerified, "effect-not-verified",
     "That effect is not verified for this controller, so nothing "
     "was sent."},
    {ErrorCode::NoChannelSelected, "no-channel-selected",
     "No lighting channel is selected, so nothing was sent."},
    {ErrorCode::DeviceNotDetected, "device-not-detected",
     "That device or header was not detected, so nothing was sent."},
    {ErrorCode::PlatformError, "platform-error",
     "Windows reported an error while talking to the controller."},
    {ErrorCode::SafeMode, "safe-mode",
     "This device is in safe mode and paused."},
    {ErrorCode::ControlHalted, "control-halted",
     "Control has stopped for motherboard safety."},
    {ErrorCode::InvalidSettings, "invalid-settings",
     "Those lighting settings are not valid, so nothing was sent."},
    {ErrorCode::StreamFailed, "stream-failed",
     "The lighting stream failed and was stopped; nothing further "
     "was sent."},
    {ErrorCode::TransportUnavailable, "transport-unavailable",
     "No HID transport is available on this platform."},
    {ErrorCode::Unknown, "unknown", "The controller command failed."},
};

}  // namespace

const char* errorCodeSlug(ErrorCode code) {
    for (const auto& info : kCodes)
        if (info.code == code) return info.slug;
    return "unknown";
}

const char* errorCodeMessage(ErrorCode code) {
    for (const auto& info : kCodes)
        if (info.code == code) return info.message;
    return "The controller command failed.";
}

std::string formatError(ErrorCode code, const std::string& detail) {
    std::string out = "[";
    out += errorCodeSlug(code);
    out += "] ";
    out += errorCodeMessage(code);
    if (!detail.empty()) out += " (" + detail + ")";
    return out;
}

ErrorCode parseErrorCode(const std::string& formatted) {
    if (formatted.empty() || formatted.front() != '[')
        return ErrorCode::Unknown;
    const size_t close = formatted.find(']');
    if (close == std::string::npos || close > 40)
        return ErrorCode::Unknown;
    const std::string slug = formatted.substr(1, close - 1);
    for (const auto& info : kCodes)
        if (slug == info.slug) return info.code;
    return ErrorCode::Unknown;
}

std::string englishReason(const std::string& rawError) {
    std::string e = lowerOf(rawError);
    std::string msg;
    // Typed path: the code decides, prose is never matched.
    const ErrorCode typed = parseErrorCode(rawError);
    if (typed != ErrorCode::Unknown && typed != ErrorCode::None) {
        msg = errorCodeMessage(typed);
        if (typed == ErrorCode::PlatformError) {
            // Keep the numeric Windows code when the detail has one.
            size_t pos = e.find("win32 error");
            std::string code;
            if (pos != std::string::npos) {
                for (size_t i = pos + 11; i < e.size() && code.size() < 12;
                     ++i)
                    if (std::isdigit((unsigned char)e[i])) code += e[i];
                    else if (!code.empty()) break;
            }
            if (!code.empty())
                msg = "Windows reported an error while talking to the "
                      "controller (error " + code + ").";
        }
    }
    // Legacy fallback for pre-typed error strings (core modules not
    // yet converted, vendor/transport prose). One shared copy lives
    // here; the apps no longer carry their own translation tables.
    else if (contains(e, "nahi mila") || contains(e, "not found") ||
             contains(e, "no hid transport"))
        msg = errorCodeMessage(ErrorCode::ControllerNotFound);
    else if (contains(e, "pehchan") || contains(e, "identity"))
        msg = errorCodeMessage(ErrorCode::IdentityUnverified);
    else if (contains(e, "conflict") || contains(e, "ownership") ||
             contains(e, "vendor") || contains(e, "exclusive"))
        msg = errorCodeMessage(ErrorCode::OwnershipConflict);
    else if (contains(e, "timeout") || contains(e, "timed out") ||
             contains(e, "jawab nahi"))
        msg = errorCodeMessage(ErrorCode::Timeout);
    else if (contains(e, "ajeeb") || contains(e, "unexpected"))
        msg = errorCodeMessage(ErrorCode::UnexpectedReply);
    else if (contains(e, "verified nahi") ||
             contains(e, "not verified") || contains(e, "catalogue"))
        msg = errorCodeMessage(ErrorCode::EffectNotVerified);
    else if (contains(e, "select nahi") || contains(e, "koi channel") ||
             contains(e, "no channel"))
        msg = errorCodeMessage(ErrorCode::NoChannelSelected);
    else if (contains(e, "detect nahi") ||
             contains(e, "not detected") ||
             contains(e, "laga hua nahi") || contains(e, "device laga"))
        msg = errorCodeMessage(ErrorCode::DeviceNotDetected);
    else if (contains(e, "win32 error")) {
        size_t pos = e.find("win32 error");
        std::string code;
        for (size_t i = pos + 11; i < e.size() && code.size() < 12; ++i)
            if (std::isdigit((unsigned char)e[i])) code += e[i];
            else if (!code.empty()) break;
        msg = "Windows reported an error while talking to the controller" +
              (code.empty() ? std::string(".")
                            : " (error " + code + ").");
    } else if (contains(e, "pehle se maujood"))
        msg = "A profile with that name already exists.";
    else if (contains(e, "default profile delete"))
        msg = "The default profile cannot be deleted. Make another "
              "profile the default first.";
    else if (contains(e, "unknown effect"))
        msg = "This effect cannot be stored in a profile yet, so "
              "the profile was not saved.";
    else if (contains(e, "safe mode"))
        msg = errorCodeMessage(ErrorCode::SafeMode);
    else if (contains(e, "band hai") || contains(e, "halt") ||
             contains(e, "stopped"))
        msg = errorCodeMessage(ErrorCode::ControlHalted);
    else {
        static const char* urduMarkers[] = {
            " nahi", " hai", " karo", " gaya", " hua", " mein", " ke ",
            " ka ",  " ki ", " par ", " aur ", " bhi", "dobara",
            "koshish"};
        bool urdu = false;
        for (const char* m : urduMarkers)
            if (contains(e, m)) { urdu = true; break; }
        if (!urdu && !rawError.empty()) {
            // Plain English from the core: show the first sentence part.
            msg = rawError.substr(0, rawError.find('|'));
            while (!msg.empty() &&
                   (msg.back() == ' ' || msg.back() == '\t'))
                msg.pop_back();
            if (!msg.empty() && msg.back() != '.') msg += '.';
        } else {
            msg = errorCodeMessage(ErrorCode::Unknown);
        }
    }
    if (contains(e, "restoration: confirmed"))
        msg += " RGB restoration: Confirmed.";
    else if (contains(e, "restoration: unconfirmed"))
        msg += " RGB restoration: Unconfirmed - the lighting was left "
               "as it is, not reset.";
    else if (contains(e, "restoration: unsupported"))
        msg += " RGB restoration: Unsupported on this device.";
    return msg;
}

}  // namespace urgb
