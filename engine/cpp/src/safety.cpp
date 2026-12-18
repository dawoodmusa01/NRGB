#include "urgb/safety.hpp"
#include "urgb/effects.hpp"  // effectCatalogue
#include "urgb/errors.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>

namespace urgb {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}
bool has(const std::string& s, const char* needle) {
    return s.find(needle) != std::string::npos;
}
SafetyVerdict refuse(SafetyError e, std::string msg) {
    return {false, e, std::move(msg)};
}

} // namespace

const char* toString(InterfaceVoltage v) {
    switch (v) {
        case InterfaceVoltage::V5Addressable: return "5V addressable (ARGB)";
        case InterfaceVoltage::V12AnalogRgb: return "12V analog RGB";
        case InterfaceVoltage::Unknown: return "unknown voltage";
    }
    return "unknown voltage";
}

InterfaceVoltage identifyVoltage(const std::string& label) {
    std::string s = lower(label);
    bool v5 = has(s, "5v") || has(s, "5 v") || has(s, "argb") ||
              has(s, "addressable") || has(s, "3-pin") || has(s, "3 pin");
    bool v12 = has(s, "12v") || has(s, "12 v") || has(s, "analog") ||
               has(s, "4-pin") || has(s, "4 pin");
    // Sirf "rgb" likha ho to pehchan nahi hoti — ARGB upar pakda gaya hai.
    if (v5 && !v12) return InterfaceVoltage::V5Addressable;
    if (v12 && !v5) return InterfaceVoltage::V12AnalogRgb;
    return InterfaceVoltage::Unknown;  // dono ya koi nahi: guess nahi
}

bool voltageCompatible(InterfaceVoltage header, InterfaceVoltage device,
                       std::string& error) {
    if (header == InterfaceVoltage::Unknown ||
        device == InterfaceVoltage::Unknown) {
        error = formatError(ErrorCode::IdentityUnverified,
                            "voltage unknown (header: " +
                                std::string(toString(header)) +
                                ", device: " + toString(device) + ")");
        return false;
    }
    if (header != device) {
        error = formatError(ErrorCode::InvalidSettings,
                            "voltage mismatch: header " +
                                std::string(toString(header)) +
                                ", device " + toString(device) +
                                "; wrong voltage can damage hardware");
        return false;
    }
    return true;
}

const char* toString(SafetyError e) {
    switch (e) {
        case SafetyError::None: return "none";
        case SafetyError::UnknownDevice: return "unknown-device";
        case SafetyError::StatusNotAllowed: return "status-not-allowed";
        case SafetyError::RamGate: return "ram-gate";
        case SafetyError::BlindSmbus: return "blind-smbus";
        case SafetyError::OwnershipNotGranted: return "ownership-not-granted";
        case SafetyError::ConflictReadOnly: return "conflict-read-only";
        case SafetyError::VoltageMismatch: return "voltage-mismatch";
        case SafetyError::VoltageUnknown: return "voltage-unknown";
        case SafetyError::UnknownEffect: return "unknown-effect";
        case SafetyError::EffectNotVerified: return "effect-not-verified";
        case SafetyError::BrightnessOutOfRange: return "brightness-out-of-range";
        case SafetyError::SpeedOutOfRange: return "speed-out-of-range";
        case SafetyError::BrightnessNotSupported: return "brightness-not-supported";
        case SafetyError::SpeedNotSupported: return "speed-not-supported";
        case SafetyError::LedCountInvalid: return "led-count-invalid";
        case SafetyError::PayloadTooLarge: return "payload-too-large";
        case SafetyError::InvalidDirection: return "invalid-direction";
        case SafetyError::IdentityUncertain: return "identity-uncertain";
        case SafetyError::DeviceNotPresent: return "device-not-present";
        case SafetyError::ControlHalted: return "control-halted";
        case SafetyError::DeviceTripped: return "device-tripped";
    }
    return "unknown";
}

SafetyVerdict validateCommand(const CommandRequest& req) {
    if (req.deviceId.empty())
        return refuse(SafetyError::UnknownDevice,
                      formatError(ErrorCode::DeviceNotDetected,
                                  "empty device id"));
    // RAM gate sab se pehle: status kuch bhi ho, Dawood ke kehne tak band.
    if (lower(req.category) == "ram" || lower(req.category) == "memory")
        return refuse(SafetyError::RamGate,
                      "RAM control is disabled until the owner enables it; refused");
    if (!mayReceiveCommands(req.status))
        return refuse(SafetyError::StatusNotAllowed,
                      std::string("device status ") + toString(req.status) +
                          "; commands are not allowed");
    if (req.transport == TransportKind::Smbus &&
        !(req.smbusVerifiedRecord && req.smbusAddressKnown))
        return refuse(SafetyError::BlindSmbus,
                      "blind SMBus writes are never allowed: a verified "
                      "record and a known address are both required");
    if (req.conflictReadOnly)
        return refuse(SafetyError::ConflictReadOnly,
                      formatError(ErrorCode::OwnershipConflict,
                                  "device is read-only"));
    if (!req.ownershipGranted)
        return refuse(SafetyError::OwnershipNotGranted,
                      formatError(ErrorCode::OwnershipConflict,
                                  "ownership not granted; select the device first"));
    // Pehchan pakki na ho to command kabhi nahi. Device laga na ho ya
    // driver usay apna pakka na kahe to refuse, guess kabhi nahi.
    if (req.identityCheck && !req.devicePresent)
        return refuse(SafetyError::DeviceNotPresent,
                      formatError(ErrorCode::DeviceNotDetected));
    if (req.identityCheck && !req.identityVerified)
        return refuse(SafetyError::IdentityUncertain,
                      formatError(ErrorCode::IdentityUnverified));
    if (req.voltageCheck) {
        std::string err;
        if (!voltageCompatible(req.headerVoltage, req.deviceVoltage, err)) {
            bool unknown = req.headerVoltage == InterfaceVoltage::Unknown ||
                           req.deviceVoltage == InterfaceVoltage::Unknown;
            return refuse(unknown ? SafetyError::VoltageUnknown
                                  : SafetyError::VoltageMismatch, err);
        }
    }
    const auto& catalogue = effectCatalogue();
    bool inCatalogue = std::find(catalogue.begin(), catalogue.end(),
                                 req.settings.effect) != catalogue.end();
    bool verifiedForDevice =
        std::find(req.verifiedEffects.begin(), req.verifiedEffects.end(),
                  req.settings.effect) != req.verifiedEffects.end();
    // Device ke verified record wala effect catalogue se bahar bhi ho
    // sakta hai (masalan motherboard lighting ke apne mode naam); dono mein na ho to refuse.
    if (!inCatalogue && !verifiedForDevice)
        return refuse(SafetyError::UnknownEffect,
                      "effect '" + req.settings.effect + "' is not in the catalogue");
    // Verified effects ki fehrist khaali ho to koi effect verified
    // nahi hai; catalogue mein hona hi kaafi nahi (supported claim
    // sirf identity + driver + verified effects ke saath).
    if (std::find(req.verifiedEffects.begin(), req.verifiedEffects.end(),
                  req.settings.effect) == req.verifiedEffects.end())
        return refuse(SafetyError::EffectNotVerified,
                      formatError(ErrorCode::EffectNotVerified,
                                  "effect '" + req.settings.effect + "'"));
    if (req.settings.brightness < 0 || req.settings.brightness > 100)
        return refuse(SafetyError::BrightnessOutOfRange,
                      "brightness is outside 0..100");
    if (req.settings.speed < 0 || req.settings.speed > 100)
        return refuse(SafetyError::SpeedOutOfRange, "speed is outside 0..100");
    if (!req.brightnessSupported && req.settings.brightness != 100)
        return refuse(SafetyError::BrightnessNotSupported,
                      "brightness is not supported on this device; refused");
    if (!req.speedSupported && req.settings.speed != 50)
        return refuse(SafetyError::SpeedNotSupported,
                      "speed is not supported on this device; refused");
    if (req.settings.direction != "forward" &&
        req.settings.direction != "reverse" &&
        req.settings.direction != "alternate")
        return refuse(SafetyError::InvalidDirection,
                      "unknown direction '" + req.settings.direction + "'");
    if (req.maxLedCount < 1 || req.ledCount < -1 || req.ledCount == 0 ||
        req.ledCount > req.maxLedCount)
        return refuse(SafetyError::LedCountInvalid,
                      "LED count is out of range; refused");
    // ledCount -1 (unknown) static/hardware effect ke liye theek hai,
    // lekin per-LED frame ke liye caller ko count maloom hona chahiye —
    // woh jaanch frame banane wale ki hai, yahan guess nahi hota.
    if (req.payloadBytes > req.maxPayloadBytes)
        return refuse(SafetyError::PayloadTooLarge,
                      "payload is too large; refused");
    return {true, SafetyError::None, "ok"};
}

// --- Retries ---
int RetryPolicy::clampedRetries() const { return std::clamp(maxRetries, 0, 5); }
int RetryPolicy::delayForAttempt(int attempt) const {
    if (attempt < 0) attempt = 0;
    double d = std::max(baseDelayMs, 0) *
               std::pow(std::clamp(multiplier, 1.0, 10.0), attempt);
    return (int)std::min(d, (double)std::clamp(maxDelayMs, 0, 60000));
}
int RetryPolicy::totalBudgetMs() const {
    int total = 0;
    for (int i = 0; i < clampedRetries(); ++i) total += delayForAttempt(i);
    return total;
}
bool RetryPolicy::shouldRetry(FailureKind kind, int attempt) const {
    if (attempt >= clampedRetries()) return false;
    // Sirf aarzi masle par retry; validation/conflict/permission par
    // dobara koshish se kuch nahi badlega aur hardware par bojh padega.
    return kind == FailureKind::TransientTimeout ||
           kind == FailureKind::DeviceBusy;
}

// --- Timeout ---
TimeoutPolicy TimeoutPolicy::clamped() const {
    auto c = [](int v) { return std::clamp(v, 10, 10000); };
    return {c(probeMs), c(writeMs), c(restoreMs)};
}

// --- Rollback journal ---
void RollbackJournal::record(JournalEntry entry) {
    std::string id = entry.deviceId;
    if (!entries_.count(id)) order_.push_back(id);
    entries_[id] = std::move(entry);
    while (entries_.size() > maxEntries_ && !order_.empty()) {
        entries_.erase(order_.front());
        order_.erase(order_.begin());
    }
}
bool RollbackJournal::has(const std::string& deviceId) const {
    return entries_.count(deviceId) != 0;
}
std::optional<RestorePlan> RollbackJournal::plan(const std::string& deviceId) const {
    auto it = entries_.find(deviceId);
    if (it == entries_.end()) return std::nullopt;
    RestorePlan p;
    p.deviceId = deviceId;
    p.settings = it->second.previous;
    p.supported = it->second.restoreSupported;
    if (p.supported) {
        p.steps = {"commands band karo",
                   "journal wali pichli setting (" + p.settings.effect +
                       ") wapas lagao",
                   "restore verified ho to hi kamyab kaho, warna saaf warning"};
    } else {
        p.steps = {"restore supported nahi: lighting jaisi hai waisi chhod do",
                   "device reset ya firmware erase kabhi nahi",
                   "user ko saaf warning do ke pichli halat wapas nahi aayi"};
    }
    return p;
}
void RollbackJournal::markRestored(const std::string& deviceId) {
    entries_.erase(deviceId);
    order_.erase(std::remove(order_.begin(), order_.end(), deviceId),
                 order_.end());
}

// --- Error log ---
void ErrorLog::add(ErrorLogEntry entry) {
    entries_.push_back(std::move(entry));
    while (entries_.size() > maxEntries_)
        entries_.erase(entries_.begin());
}
size_t ErrorLog::countByCode(SafetyError code) const {
    return (size_t)std::count_if(entries_.begin(), entries_.end(),
                                 [&](const ErrorLogEntry& e) {
                                     return e.code == code;
                                 });
}
std::string ErrorLog::format(const ErrorLogEntry& e) const {
    return "[" + std::to_string(e.timeMs) + "ms] " + e.module + " " +
           toString(e.code) + " device=" +
           (e.deviceId.empty() ? "-" : e.deviceId) + " " + e.message;
}

// --- Safety supervisor ---
bool isMotherboardCritical(const std::string& category,
                           const std::string& connection) {
    std::string c = lower(category), conn = lower(connection);
    if (c == "motherboard" || c == "argb-header" || c == "header" ||
        c == "led-strip" || c == "strip")
        return true;
    // Header par lagi cheez (fan/strip) motherboard controller se chalti
    // hai; alag USB controller wali cheez motherboard-critical nahi.
    if (conn == "header" || conn == "argb-header" || conn == "motherboard")
        return true;
    return false;
}

const char* toString(IssueKind k) {
    switch (k) {
        case IssueKind::ValidationRefused: return "validation-refused";
        case IssueKind::IdentityUncertain: return "identity-uncertain";
        case IssueKind::TransportError: return "transport-error";
        case IssueKind::Timeout: return "timeout";
        case IssueKind::UnexpectedReply: return "unexpected-reply";
        case IssueKind::Conflict: return "conflict";
        case IssueKind::OwnershipDoubt: return "ownership-doubt";
        case IssueKind::DriverException: return "driver-exception";
        case IssueKind::RestoreFailed: return "restore-failed";
        case IssueKind::DeviceGone: return "device-gone";
    }
    return "transport-error";
}

IssueKind classifyFailure(const std::string& errorText) {
    // Typed error codes decide first; prose matching below is only
    // for legacy/vendor/transport text without a code.
    switch (parseErrorCode(errorText)) {
        case ErrorCode::Timeout: return IssueKind::Timeout;
        case ErrorCode::UnexpectedReply: return IssueKind::UnexpectedReply;
        case ErrorCode::OwnershipConflict: return IssueKind::OwnershipDoubt;
        case ErrorCode::ControllerNotFound:
        case ErrorCode::DeviceNotDetected: return IssueKind::DeviceGone;
        case ErrorCode::IdentityUnverified:
        case ErrorCode::EffectNotVerified:
            return IssueKind::IdentityUncertain;
        case ErrorCode::InvalidSettings:
        case ErrorCode::NoChannelSelected:
            return IssueKind::ValidationRefused;
        default: break;
    }
    std::string s = lower(errorText);
    if (has(s, "timeout") || has(s, "timed out") || has(s, "waqt par jawab nahi"))
        return IssueKind::Timeout;
    if (has(s, "unexpected") || has(s, "ajeeb") || has(s, "samajh nahi aaya") ||
        has(s, "invalid response") || has(s, "marker"))
        return IssueKind::UnexpectedReply;
    if (has(s, "exclusive") || has(s, "conflict") || has(s, "owned by") ||
        has(s, "access denied") || has(s, "permission"))
        return IssueKind::Conflict;
    if (has(s, "ownership"))
        return IssueKind::OwnershipDoubt;
    if (has(s, "exception") || has(s, "crash"))
        return IssueKind::DriverException;
    if (has(s, "nahi mila") || has(s, "not present") || has(s, "disconnect") ||
        has(s, "laga hua nahi"))
        return IssueKind::DeviceGone;
    if (has(s, "pehchan") || has(s, "identity") || has(s, "verified nahi"))
        return IssueKind::IdentityUncertain;
    if (has(s, "jaanch mein fail") || has(s, "validation"))
        return IssueKind::ValidationRefused;
    return IssueKind::TransportError;
}

int64_t safetyNowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string formatIssue(const SafetyIssue& issue) {
    std::time_t t = (std::time_t)(issue.timeMs / 1000);
    char ts[32] = {};
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &tm);
    std::string line = std::string(ts) + " [safety] device=" +
                       (issue.deviceId.empty() ? "-" : issue.deviceId) +
                       " category=" +
                       (issue.category.empty() ? "-" : issue.category) +
                       " issue=" + toString(issue.kind) + ": " + issue.message;
    if (issue.controlHalted)
        line += " | ALL CONTROL STOPPED (motherboard safety), "
                "no retry will be attempted";
    if (!issue.restoration.empty())
        line += " | RGB restoration: " + issue.restoration;
    return line;
}

SafetyIssue SafetySupervisor::reportIssue(const std::string& deviceId,
                                          const std::string& category,
                                          const std::string& connection,
                                          IssueKind kind, std::string message,
                                          bool halt, int64_t timeMs) {
    SafetyIssue issue;
    issue.timeMs = timeMs > 0 ? timeMs : safetyNowMs();
    issue.deviceId = deviceId;
    issue.category = category;
    issue.kind = kind;
    issue.message = std::move(message);
    issue.motherboardCritical = isMotherboardCritical(category, connection);
    // Device hamesha tripped: usay command band jab tak user reset na kare.
    if (!deviceId.empty()) tripped_[deviceId] = true;
    // Motherboard ki galti par poori app ka control ruk jata hai.
    if (halt && issue.motherboardCritical && !halted_) {
        halted_ = true;
        haltReason_ = issue.message;
        issue.controlHalted = true;
    } else if (halted_) {
        issue.controlHalted = true;
    }
    issues_.push_back(issue);
    while (issues_.size() > maxIssues_)
        issues_.erase(issues_.begin());
    return issue;
}

bool SafetySupervisor::deviceTripped(const std::string& deviceId) const {
    auto it = tripped_.find(deviceId);
    return it != tripped_.end() && it->second;
}

bool SafetySupervisor::mayCommand(const std::string& deviceId,
                                  std::string& reason) const {
    if (halted_) {
        reason = formatError(ErrorCode::ControlHalted, haltReason_) +
                 " Review the issue, then reset it yourself; no retry "
                 "will be attempted.";
        return false;
    }
    if (deviceTripped(deviceId)) {
        reason = formatError(ErrorCode::SafeMode,
                             "review the issue, then reset it yourself");
        return false;
    }
    return true;
}

void SafetySupervisor::noteRestoration(const std::string& deviceId,
                                       const std::string& restoration) {
    for (auto it = issues_.rbegin(); it != issues_.rend(); ++it) {
        if (it->deviceId == deviceId) {
            it->restoration = restoration;
            return;
        }
    }
}

bool SafetySupervisor::retryAllowed(const std::string& category,
                                    const std::string& connection,
                                    FailureKind kind, int attempt,
                                    const RetryPolicy& policy) const {
    // Motherboard par baar baar koshish bilkul nahi: ek galti, control band.
    if (isMotherboardCritical(category, connection)) return false;
    if (halted_) return false;
    return policy.shouldRetry(kind, attempt);
}

bool SafetySupervisor::resetByUser(bool userConfirmed) {
    if (!userConfirmed) return false;  // khud recovery kabhi nahi
    halted_ = false;
    haltReason_.clear();
    tripped_.clear();
    return true;
}

bool SafetySupervisor::resetDeviceByUser(const std::string& deviceId,
                                         bool userConfirmed) {
    if (!userConfirmed) return false;
    if (halted_) return false;  // poora halt sirf poore reset se khulega
    tripped_.erase(deviceId);
    return true;
}

} // namespace urgb
