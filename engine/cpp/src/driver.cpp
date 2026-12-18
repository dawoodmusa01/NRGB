#include "urgb/driver.hpp"
#include "urgb/errors.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <thread>

namespace urgb {
namespace {
std::string lowerOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}
TransportKind transportOf(const DeviceRecord& device) {
    std::string c = lowerOf(device.connection);
    if (c == "smbus") return TransportKind::Smbus;
    if (c == "header" || c == "argb-header") return TransportKind::Header;
    if (c == "usb-hid" || c == "usb") return TransportKind::UsbHid;
    return TransportKind::Other;
}
// Hifazati refuse (gate band hai, command gaya hi nahi) par device trip
// nahi hota; baaki har validation galti par device band, motherboard
// par poora control band.
bool isProtectiveRefusal(SafetyError e) {
    return e == SafetyError::RamGate || e == SafetyError::StatusNotAllowed ||
           e == SafetyError::OwnershipNotGranted ||
           e == SafetyError::ConflictReadOnly;
}
FailureKind failureKindOf(IssueKind k, const std::string& error) {
    if (k == IssueKind::Timeout) return FailureKind::TransientTimeout;
    std::string s = lowerOf(error);
    if (s.find("busy") != std::string::npos) return FailureKind::DeviceBusy;
    if (k == IssueKind::Conflict || k == IssueKind::OwnershipDoubt)
        return FailureKind::Conflict;
    if (k == IssueKind::ValidationRefused || k == IssueKind::IdentityUncertain)
        return FailureKind::Validation;
    return FailureKind::Unknown;
}
} // namespace

void DriverManager::addDriver(std::shared_ptr<IDriver> driver) {
    if (!driver) {  // nullptr driver identify par crash karta tha
        logger_.error("driver", "null driver register refuse");
        return;
    }
    drivers_.push_back(std::move(driver));
}

CommandRequest DriverManager::buildRequest(const DeviceRecord& device,
                                           const EffectSettings& settings) const {
    CommandRequest req;
    req.deviceId = device.id;
    req.status = device.status;
    req.category = device.category;
    req.transport = transportOf(device);
    req.ownershipGranted = ownership_.mayWrite(device.id);
    req.conflictReadOnly = ownership_.hasConflict(device.id);
    req.devicePresent = device.present;
    req.settings = settings;
    req.verifiedEffects = device.effects;
    req.brightnessSupported = device.brightnessSupport;
    req.speedSupported = device.speedSupport;
    req.ledCount = device.ledCount;
    // SMBus verified/address yahan kabhi true nahi hota: RAM scope se
    // bahar hai aur blind SMBus hamesha refuse hai.
    return req;
}

void DriverManager::reportIssue(const DeviceRecord& device, IssueKind kind,
                                const std::string& message, bool halt) {
    SafetyIssue issue = safety_.reportIssue(device.id, device.category,
                                            device.connection, kind, message,
                                            halt);
    // Har issue log mein waqt ke saath, taake Dawood dekh sake.
    logger_.error("safety", formatIssue(issue));
    cancelQueued(device.id);
    if (issue.controlHalted) {
        // Poora control band: saari queued writes cancel, koi nahi jayegi.
        if (!queue_.empty())
            logger_.error("safety", "control halt: " +
                                        std::to_string(queue_.size()) +
                                        " queued writes cancel");
        queue_.clear();
    }
}

void DriverManager::reportStreamFailure(const DeviceRecord& device,
                                        const std::string& error) {
    reportIssue(device, classifyFailure(error),
                "streaming write fail: " + error +
                    " -- stream band, dobara koshish nahi hogi");
}

std::shared_ptr<IDriver> DriverManager::identifyDriver(const DeviceRecord& device,
                                                       std::string& error) {
    std::shared_ptr<IDriver> match;
    int matches = 0;
    for (auto& driver : drivers_) {
        try {
            std::string probeError;
            if (driver->probe(device, probeError)) {
                ++matches;
                match = driver;
            }
        } catch (const std::exception& e) {
            error = std::string("driver exception isolated: ") + e.what();
            reportIssue(device, IssueKind::DriverException,
                        "driver failed during identification: " + error +
                            " — control stopped, no retry");
            return nullptr;
        } catch (...) {
            error = "driver exception isolated: unknown exception";
            reportIssue(device, IssueKind::DriverException,
                        "driver failed during identification: " + error +
                            " — control stopped, no retry");
            return nullptr;
        }
    }
    if (matches == 0) {
        error = formatError(ErrorCode::IdentityUnverified,
                            "no verified driver claims this device");
        reportIssue(device, IssueKind::IdentityUncertain, error);
        return nullptr;
    }
    if (matches > 1) {
        error = formatError(ErrorCode::IdentityUnverified,
                            std::to_string(matches) +
                                " drivers claim this device");
        reportIssue(device, IssueKind::IdentityUncertain, error);
        return nullptr;
    }
    return match;
}

bool DriverManager::apply(const DeviceRecord& device, const EffectSettings& settings,
                          std::string& error) {
    if (shutdown_) { error = "the application is shutting down; no new writes"; return false; }
    // Halt/trip sab se pehle: band control par koi command nahi.
    std::string gateReason;
    if (!safety_.mayCommand(device.id, gateReason)) {
        error = gateReason;
        logger_.error("safety", device.id + " command refuse: " + error);
        return false;
    }
    // 1) Hardware chhune se pehle poori jaanch (pehchan ke ilawa).
    CommandRequest req = buildRequest(device, settings);
    req.identityCheck = false;
    SafetyVerdict verdict = validateCommand(req);
    if (!verdict.allowed) {
        error = verdict.message;
        if (isProtectiveRefusal(verdict.error)) {
            logger_.warn("safety", device.id + " command refuse: " + error);
        } else {
            reportIssue(device,
                        verdict.error == SafetyError::DeviceNotPresent
                            ? IssueKind::DeviceGone
                            : IssueKind::ValidationRefused,
                        "command validation failed: " + error +
                            " — nothing was sent, control stopped");
        }
        return false;
    }
    if (!device.present) {
        error = formatError(ErrorCode::DeviceNotDetected);
        reportIssue(device, IssueKind::DeviceGone,
                    error + " — control stopped, no retry");
        return false;
    }
    // 2) Pehchan pakki: bilkul ek verified driver device ko apna kahe.
    auto driver = identifyDriver(device, error);
    if (!driver) return false;
    // 3) Aakhri jaanch pehchan ke saath.
    req.identityCheck = true;
    req.identityVerified = true;
    verdict = validateCommand(req);
    if (!verdict.allowed) {
        error = verdict.message;
        reportIssue(device, IssueKind::ValidationRefused,
                    "command aakhri jaanch mein fail: " + error +
                        " — command bheja hi nahi gaya, control band");
        return false;
    }
    // 4) Command. Motherboard par sirf EK koshish, retry kabhi nahi.
    //    Baaki par sirf aarzi timeout/busy par bounded retry.
    for (int attempt = 0;; ++attempt) {
        std::string attemptError;
        bool ok = false;
        try {
            ok = driver->apply(device, settings, attemptError);
        } catch (const std::exception& e) {
            attemptError = std::string("driver exception isolated: ") + e.what();
            error = attemptError;
            reportIssue(device, IssueKind::DriverException,
                        "driver fail: " + attemptError +
                            " — control band, dobara koshish nahi hogi");
            return false;
        } catch (...) {
            error = "driver exception isolated: unknown exception";
            reportIssue(device, IssueKind::DriverException,
                        "driver fail: " + error +
                            " — control band, dobara koshish nahi hogi");
            return false;
        }
        if (ok) return true;
        IssueKind kind = classifyFailure(attemptError);
        FailureKind fk = failureKindOf(kind, attemptError);
        if (safety_.retryAllowed(device.category, device.connection, fk,
                                 attempt, retryPolicy_)) {
            logger_.warn("safety", device.id + " aarzi masla (" +
                                       attemptError + "), bounded retry " +
                                       std::to_string(attempt + 1));
            std::this_thread::sleep_for(
                std::chrono::milliseconds(retryPolicy_.delayForAttempt(attempt)));
            continue;
        }
        error = attemptError.empty() ? "the driver refused the command"
                                     : attemptError;
        // A vendor/exclusive-access ownership conflict is device-scoped.
        // Even on a motherboard, it must not trigger the global motherboard
        // safety halt: the affected device is isolated by SelectionManager,
        // while unrelated devices remain usable. Other motherboard faults
        // retain the stricter global halt policy.
        const bool haltWholeController =
            kind != IssueKind::Conflict && kind != IssueKind::OwnershipDoubt;
        reportIssue(device, kind,
                    "command failed: " + error +
                        " — commands to this device stopped, ownership "
                        "released, SAFE MODE; no retry",
                    haltWholeController);
        return false;
    }
}

bool DriverManager::restore(const DeviceRecord& device, std::string& error) {
    if (shutdown_) { error = "the application is shutting down; no restore write"; return false; }
    // Restore bhi ek write hai: vendor conflict / unknown ownership
    // mein device vendor ke paas hai, us par restore command bhi
    // nahi jayega. Restoration Unconfirmed rahegi, jhooti nahi.
    if (ownership_.hasConflict(device.id)) {
        error = formatError(ErrorCode::OwnershipConflict,
                            "device is read-only; restore not sent, "
                            "restoration unconfirmed");
        logger_.warn("safety", device.id + " restore refuse: " + error);
        safety_.noteRestoration(device.id, "Unconfirmed");
        return false;
    }
    // Restore band control ke baad bhi ek dafa ho sakta hai (purani
    // roshni wapas), lekin baar baar kabhi nahi aur pehchan pakki
    // honay par hi. RAM ko restore command bhi kabhi nahi.
    if (lowerOf(device.category) == "ram" ||
        lowerOf(device.connection) == "smbus") {
        error = "RAM control is disabled until the owner enables it; refused";
        logger_.warn("safety", device.id + " restore refuse: " + error);
        return false;
    }
    if (!mayReceiveCommands(device.status)) {
        error = std::string("device status ") + toString(device.status) +
                "; restore commands are not allowed";
        logger_.warn("safety", device.id + " restore refuse: " + error);
        return false;
    }
    if (!device.present) {
        error = formatError(ErrorCode::DeviceNotDetected,
                            "restoration unconfirmed");
        reportIssue(device, IssueKind::DeviceGone, error, false);
        return false;
    }
    if (safety_.halted() && restoreAttemptedAfterHalt_.count(device.id)) {
        error = formatError(ErrorCode::ControlHalted,
                            "one restore attempt was already made; "
                            "restoration unconfirmed");
        logger_.error("safety", device.id + " restore refuse: " + error);
        return false;
    }
    auto driver = identifyDriver(device, error);
    if (!driver) {
        safety_.noteRestoration(device.id, "Unconfirmed");
        return false;
    }
    if (safety_.halted()) restoreAttemptedAfterHalt_.insert(device.id);
    try {
        if (driver->restore(device, error)) {
            safety_.noteRestoration(device.id, "Confirmed");
            return true;
        }
    } catch (const std::exception& e) {
        error = std::string("driver exception isolated: ") + e.what();
        reportIssue(device, IssueKind::DriverException,
                    "driver restore failed: " + error +
                        " — restoration unconfirmed");
        // Is restore ne khud halt kiya ho to doosri koshish band hai.
        restoreAttemptedAfterHalt_.insert(device.id);
        safety_.noteRestoration(device.id, "Unconfirmed");
        return false;
    } catch (...) {
        error = "driver exception isolated: unknown exception";
        reportIssue(device, IssueKind::DriverException,
                    "driver restore failed: " + error +
                        " — restoration unconfirmed");
        restoreAttemptedAfterHalt_.insert(device.id);
        safety_.noteRestoration(device.id, "Unconfirmed");
        return false;
    }
    if (error.empty()) error = "restore failed";
    restoreAttemptedAfterHalt_.insert(device.id);
    reportIssue(device, IssueKind::RestoreFailed,
                "previous lighting was not restored: " + error +
                    " — restoration unconfirmed, lighting left as it "
                    "is, not reset");
    safety_.noteRestoration(device.id, "Unconfirmed");
    return false;
}

bool DriverManager::resetSafetyByUser(bool userConfirmed) {
    if (!safety_.resetByUser(userConfirmed)) {
        if (!userConfirmed)
            logger_.warn("safety", "reset refused: no confirmed user reset");
        return false;
    }
    restoreAttemptedAfterHalt_.clear();
    logger_.info("safety", "user ke pakke reset par control wapas mila; "
                           "device khud select karna hoga");
    return true;
}

bool DriverManager::resetDeviceSafetyByUser(const std::string& deviceId,
                                            bool userConfirmed) {
    if (!safety_.resetDeviceByUser(deviceId, userConfirmed)) return false;
    logger_.info("safety", deviceId + " user ke pakke reset par band khatam; "
                                      "device khud select karna hoga");
    return true;
}

bool DriverManager::queueApply(const DeviceRecord& device, const EffectSettings& settings,
                               std::string& error) {
    if (shutdown_) { error = "the application is shutting down; no new writes"; return false; }
    std::string gateReason;
    if (!safety_.mayCommand(device.id, gateReason)) {
        error = gateReason;
        logger_.error("safety", device.id + " queued command refuse: " + error);
        return false;
    }
    // Queue mein dalne se pehle bhi jaanch; pehchan process ke waqt
    // dobara pakki hogi (apply ke andar).
    CommandRequest req = buildRequest(device, settings);
    req.identityCheck = false;
    SafetyVerdict verdict = validateCommand(req);
    if (!verdict.allowed) {
        error = verdict.message;
        if (isProtectiveRefusal(verdict.error)) {
            logger_.warn("safety", device.id + " queued command refuse: " + error);
        } else {
            reportIssue(device, IssueKind::ValidationRefused,
                        "queued command validation failed: " + error +
                            " — nothing was sent, control stopped");
        }
        return false;
    }
    if (!device.present) {
        error = formatError(ErrorCode::DeviceNotDetected);
        reportIssue(device, IssueKind::DeviceGone,
                    error + " — control stopped, no retry");
        return false;
    }
    // Queue ki hadd: be-lagaam queued writes memory bhi khayengi aur
    // purani settings baad mein achanak lag bhi sakti hain.
    if (queue_.size() >= 256) {
        error = "the write queue is full; new queued write refused";
        return false;
    }
    queue_.push_back({device, settings});
    return true;
}

int DriverManager::processQueue(std::string& error) {
    int done = 0;
    auto pending = std::move(queue_);
    queue_.clear();
    for (size_t i = 0; i < pending.size(); ++i) {
        if (shutdown_) {  // baaki cancel, bheji nahi jayengi
            error = "shutdown: " + std::to_string(pending.size() - i) +
                    " queued writes cancelled";
            break;
        }
        auto& w = pending[i];
        std::string e;
        if (apply(w.device, w.settings, e)) {
            ++done;
            continue;
        }
        // Ek galti par queue ruk jati hai; baaki writes cancel, kabhi
        // nahi jayengi. Motherboard galti par poora control pehle hi
        // halt ho chuka hota hai.
        error = e;
        if (i + 1 < pending.size())
            logger_.error("safety", "queue stopped: " +
                                        std::to_string(pending.size() - i - 1) +
                                        " remaining writes cancelled");
        break;
    }
    return done;
}

int DriverManager::cancelQueued(const std::string& deviceId) {
    int before = (int)queue_.size();
    std::vector<QueuedWrite> kept;
    for (auto& w : queue_)
        if (w.device.id != deviceId) kept.push_back(std::move(w));
    queue_ = std::move(kept);
    int cancelled = before - (int)queue_.size();
    if (cancelled > 0)
        logger_.warn("driver", deviceId + " ki " + std::to_string(cancelled) +
                                   " queued writes cancel");
    return cancelled;
}

int DriverManager::queuedCount(const std::string& deviceId) const {
    int n = 0;
    for (const auto& w : queue_)
        if (w.device.id == deviceId) ++n;
    return n;
}

void DriverManager::shutdown() {
    shutdown_ = true;
    if (!queue_.empty())
        logger_.warn("driver", "shutdown: " + std::to_string(queue_.size()) +
                                   " queued writes cancel");
    queue_.clear();
}
} // namespace urgb
