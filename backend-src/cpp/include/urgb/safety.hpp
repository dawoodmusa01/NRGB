#pragma once
#include "urgb/types.hpp"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace urgb {

// Stage 9 — Safety layer. Har hardware command yahan se guzar kar jaye:
// validation fail ho to command refuse, aadha-adhoora kabhi nahi.
//
// Dawood ka sakht order (2026-12-12): sab se pehle motherboard ko kuch
// nahi hona chahiye. Thodi si bhi galti — validation refuse, pehchan ka
// shak, timeout, ajeeb jawab, conflict, ownership ka shak — detect ho to
// us device ko commands foran band, ownership release, SAFE MODE, aur
// saaf message ke issue kya hai. Motherboard (onboard + ARGB headers par
// lage fans) par ek galti par POORI app ka control ruk jata hai, khud
// dobara koshish kabhi nahi hoti; user ko bata kar ruk jate hain aur
// sirf user ke pakke reset par hi control wapas milta hai.
// Usool:
// - 5V addressable (ARGB, 3-pin) aur 12V analog (RGB, 4-pin) alag cheezein
//   hain; mismatch par refuse, pehchan na ho to bhi refuse (guess nahi).
// - Blind SMBus kabhi nahi: verified record + maloom address ke baghair
//   SMBus write refuse. RAM category is ke ilawa bhi band hai jab tak
//   Dawood khud na kahe (selection wala gate yahan bhi hai).
// - Retries bounded hain, backoff ke saath; validation/conflict wali
//   ghalti par retry nahi hota.
// - Rollback journal pichli setting yaad rakhta hai taake restore ka
//   plan hamesha maujood ho; restore supported na ho to plan saaf kehta
//   hai, jhooti kamyabi nahi.

enum class InterfaceVoltage { Unknown, V5Addressable, V12AnalogRgb };
const char* toString(InterfaceVoltage v);
// Naam/label se pehchan: "5V ARGB", "3-pin addressable", "12V RGB",
// "4-pin analog" waghera. Dono ya koi bhi nishani na mile to Unknown.
InterfaceVoltage identifyVoltage(const std::string& label);
// Header aur lagi hui cheez ka voltage milna lazmi hai; Unknown bhi refuse.
bool voltageCompatible(InterfaceVoltage header, InterfaceVoltage device,
                       std::string& error);

enum class SafetyError {
    None, UnknownDevice, StatusNotAllowed, RamGate, BlindSmbus,
    OwnershipNotGranted, ConflictReadOnly, VoltageMismatch, VoltageUnknown,
    UnknownEffect, EffectNotVerified, BrightnessOutOfRange, SpeedOutOfRange,
    BrightnessNotSupported, SpeedNotSupported,
    LedCountInvalid, PayloadTooLarge, InvalidDirection,
    IdentityUncertain, DeviceNotPresent, ControlHalted, DeviceTripped
};
const char* toString(SafetyError e);

enum class TransportKind { UsbHid, Smbus, Header, Other };

struct CommandRequest {
    std::string deviceId;
    CompatibilityStatus status = CompatibilityStatus::UnknownHardware;
    std::string category;            // "motherboard", "ram", ...
    TransportKind transport = TransportKind::UsbHid;
    bool ownershipGranted = false;   // selection/ownership gate se mila
    bool conflictReadOnly = false;   // Stage 5 conflict manager se
    // Pehchan pakki hona lazmi hai: verified record + device laga hua +
    // bilkul ek driver usay apna kahe. Shak ho to command refuse.
    // identityCheck=false sirf DriverManager ki pre-check ke liye hai
    // (hardware chhune se pehle baaki jaanch); aakhri jaanch hamesha
    // identityCheck=true ke saath hoti hai. Default fail-closed hai.
    bool identityCheck = true;
    bool identityVerified = false;
    bool devicePresent = false;
    // SMBus ke liye dono lazmi, warna blind SMBus refuse
    bool smbusVerifiedRecord = false;
    bool smbusAddressKnown = false;
    // Voltage: header wale devices ke liye dono bharo; baaki Unknown rakho
    // aur voltageCheck=false rakho.
    bool voltageCheck = false;
    InterfaceVoltage headerVoltage = InterfaceVoltage::Unknown;
    InterfaceVoltage deviceVoltage = InterfaceVoltage::Unknown;
    EffectSettings settings;
    std::vector<std::string> verifiedEffects;  // device record ke effects
    // Brightness/speed sirf wahan jahan device record support kahe.
    // Support na ho aur value neutral (brightness 100 / speed 50) se
    // alag ho to refuse: chup chaap ignore karna jhooti kamyabi hai.
    bool brightnessSupported = true;
    bool speedSupported = true;
    int ledCount = -1;               // -1 = unknown, guess nahi
    int maxLedCount = 1024;          // header/controller ki had
    size_t payloadBytes = 0;
    size_t maxPayloadBytes = 4096;
};

struct SafetyVerdict {
    bool allowed = false;
    SafetyError error = SafetyError::None;
    std::string message;             // user ko dikhane wali saaf wajah
};
SafetyVerdict validateCommand(const CommandRequest& req);

// --- Bounded retries + backoff ---
enum class FailureKind { TransientTimeout, DeviceBusy, Validation, Conflict,
                         Permission, Unknown };
struct RetryPolicy {
    int maxRetries = 2;              // clamp 0..5, is se zyada kabhi nahi
    int baseDelayMs = 50;
    int maxDelayMs = 1000;
    double multiplier = 2.0;
    int clampedRetries() const;
    // attempt 0 = pehli retry se pehle ka waqfa.
    int delayForAttempt(int attempt) const;
    int totalBudgetMs() const;       // saare waqfon ka majmua
    bool shouldRetry(FailureKind kind, int attempt) const;
};

// --- Timeout policy ---
struct TimeoutPolicy {
    int probeMs = 500;
    int writeMs = 250;
    int restoreMs = 500;
    // Had se bahar values clamp: 10ms se kam nahi, 10s se zyada nahi.
    TimeoutPolicy clamped() const;
    int64_t deadlineMs(int64_t startMs, int timeoutMs) const {
        return startMs + timeoutMs;
    }
    bool expired(int64_t startMs, int timeoutMs, int64_t nowMs) const {
        return nowMs >= startMs + timeoutMs;
    }
};

// --- Rollback journal ---
struct JournalEntry {
    std::string deviceId;
    EffectSettings previous;         // command se pehle wali setting
    bool restoreSupported = false;
    int64_t recordedAtMs = 0;
    std::string note;
};
struct RestorePlan {
    std::string deviceId;
    EffectSettings settings;         // wapas lagane wali setting
    bool supported = false;          // false = restore try hi na karo
    std::vector<std::string> steps;  // safe kadam, warning samet
};
class RollbackJournal {
public:
    explicit RollbackJournal(size_t maxEntries = 64) : maxEntries_(maxEntries) {}
    // Command bhejne se PEHLE pichli setting record karo.
    void record(JournalEntry entry);
    std::optional<RestorePlan> plan(const std::string& deviceId) const;
    bool has(const std::string& deviceId) const;
    void markRestored(const std::string& deviceId);  // entry hata do
    size_t size() const { return entries_.size(); }
    void clear() { entries_.clear(); }
private:
    std::map<std::string, JournalEntry> entries_;  // per device aakhri
    std::vector<std::string> order_;               // purani pehle nikle
    size_t maxEntries_;
};

// --- Error log (in-memory, bounded; file Logger alag hai) ---
struct ErrorLogEntry {
    int64_t timeMs = 0;
    std::string module;
    SafetyError code = SafetyError::None;
    std::string deviceId;
    std::string message;
};
class ErrorLog {
public:
    explicit ErrorLog(size_t maxEntries = 256) : maxEntries_(maxEntries) {}
    void add(ErrorLogEntry entry);
    const std::vector<ErrorLogEntry>& entries() const { return entries_; }
    size_t countByCode(SafetyError code) const;
    std::string format(const ErrorLogEntry& e) const;  // ek saaf line
    void clear() { entries_.clear(); }
private:
    std::vector<ErrorLogEntry> entries_;
    size_t maxEntries_;
};

// --- Safety supervisor: galti detect -> foran band + saaf wajah ---
// Motherboard-critical device: motherboard khud, aur ARGB header par
// lagi har cheez (fans/strip) kyunki wo motherboard ke controller se
// chalti hai. Alag USB fan controller motherboard-critical nahi hai.
bool isMotherboardCritical(const std::string& category,
                           const std::string& connection);

enum class IssueKind {
    ValidationRefused,   // command jaanch mein fail, bheja hi nahi gaya
    IdentityUncertain,   // pehchan pakki nahi / do driver dawa karein
    TransportError,      // write/read fail
    Timeout,             // jawab waqt par nahi aaya
    UnexpectedReply,     // ajeeb jawab, samajh nahi aaya
    Conflict,            // vendor conflict / exclusive access
    OwnershipDoubt,      // ownership ka shak
    DriverException,     // driver crash/exception, isolate kiya gaya
    RestoreFailed,       // purani roshni wapas confirm nahi hui
    DeviceGone           // device laga hi nahi / disconnect
};
const char* toString(IssueKind k);
// Driver ke error text se issue ki qisam. Samajh na aaye to TransportError
// (sab se sakht bartao: device band, motherboard par poora control band).
IssueKind classifyFailure(const std::string& errorText);

struct SafetyIssue {
    int64_t timeMs = 0;              // epoch ms, log mein waqt ke saath
    std::string deviceId;
    std::string category;
    IssueKind kind = IssueKind::TransportError;
    std::string message;             // user ko dikhane wali saaf wajah
    bool motherboardCritical = false;
    bool controlHalted = false;      // is issue ne poora control roka
    std::string restoration;         // Confirmed/Unconfirmed/Unsupported/""
};
// "2026-12-12 11:59:48 [safety] motherboard ... issue: ..." jaisi line.
std::string formatIssue(const SafetyIssue& issue);
int64_t safetyNowMs();

// Supervisor har galti yaad rakhta hai aur control band kar deta hai:
// - Jis device par galti hui, wo tripped hai: usay koi command nahi
//   jayegi jab tak user pakka reset na kare.
// - Motherboard-critical galti par poori app ka control halt ho jata
//   hai: kisi device ko command nahi, khud dobara koshish kabhi nahi.
// - Bahari vendor conflict / ownership shak (assessOwnership wala
//   raasta) sirf us device ko SAFE MODE mein dalta hai, poori app nahi
//   rokti; wo reportIssue mein halt=false ke saath aata hai.
// - Reset sirf user ke pakke kehne par (userConfirmed=true); khud
//   recovery, timer ya reconnect par kabhi nahi.
class SafetySupervisor {
public:
    explicit SafetySupervisor(size_t maxIssues = 256) : maxIssues_(maxIssues) {}

    // Galti record karo aur control band karo. halt=true ho aur device
    // motherboard-critical ho to poora control ruk jata hai.
    SafetyIssue reportIssue(const std::string& deviceId,
                            const std::string& category,
                            const std::string& connection, IssueKind kind,
                            std::string message, bool halt = true,
                            int64_t timeMs = 0);
    bool halted() const { return halted_; }
    const std::string& haltReason() const { return haltReason_; }
    bool deviceTripped(const std::string& deviceId) const;
    // Command ja sakta hai ya nahi, wajah ke saath.
    bool mayCommand(const std::string& deviceId, std::string& reason) const;
    const std::vector<SafetyIssue>& issues() const { return issues_; }
    const SafetyIssue* lastIssue() const {
        return issues_.empty() ? nullptr : &issues_.back();
    }
    void noteRestoration(const std::string& deviceId,
                         const std::string& restoration);
    // Motherboard par retry kabhi nahi; baaki devices par sirf aarzi
    // masle par bounded retry (RetryPolicy).
    bool retryAllowed(const std::string& category,
                      const std::string& connection, FailureKind kind,
                      int attempt, const RetryPolicy& policy) const;
    // Sirf user ka pakka reset. userConfirmed=false ho to kuch nahi hota.
    bool resetByUser(bool userConfirmed);
    bool resetDeviceByUser(const std::string& deviceId, bool userConfirmed);

private:
    std::vector<SafetyIssue> issues_;
    std::map<std::string, bool> tripped_;
    bool halted_ = false;
    std::string haltReason_;
    size_t maxIssues_;
};

} // namespace urgb
