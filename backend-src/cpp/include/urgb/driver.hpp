#pragma once
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include "urgb/safety.hpp"
#include "urgb/types.hpp"
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace urgb {

// One isolated hardware backend. Implementations must validate every
// command against the device record and never write to unknown hardware.
class IDriver {
public:
    virtual ~IDriver() = default;
    virtual std::string name() const = 0;
    virtual bool probe(const DeviceRecord& device, std::string& error) = 0;
    virtual bool apply(const DeviceRecord& device, const EffectSettings& settings,
                       std::string& error) = 0;
    virtual bool restore(const DeviceRecord& device, std::string& error) = 0;
};

// Driver manager: har command ka ek hi darwaza.
// Dawood ka safety order yahan laagu hota hai:
// - Har command se pehle validateCommand; pehchan pakki na ho (device
//   laga na ho, koi driver apna na kahe, ya do driver dawa karein) to
//   command refuse, hardware ko haath nahi lagta.
// - Koi bhi error/timeout/ajeeb jawab/conflict/ownership shak aaye to
//   device tripped (SAFE MODE), issue waqt ke saath log mein, saaf wajah.
// - Motherboard (onboard + ARGB headers/fans) par ek galti par POORI
//   app ka control halt, retry bilkul nahi, khud dobara koshish kabhi
//   nahi. Sirf user ke pakke reset par control wapas milta hai.
// - Baaki devices par sirf aarzi timeout/busy par bounded retry.
// - RAM ko kabhi command nahi (Dawood ke kehne tak scope se bahar).
// Thread-affinity: ye manager single-thread (UI thread) ke liye hai;
// doosre thread se bulana ho to caller bahar se serialize kare.
// Logger is ke bar-aks thread-safe hai.
class DriverManager {
public:
    DriverManager(OwnershipManager& ownership, Logger& logger)
        : ownership_(ownership), logger_(logger) {}
    void addDriver(std::shared_ptr<IDriver> driver);
    bool apply(const DeviceRecord& device, const EffectSettings& settings, std::string& error);
    bool restore(const DeviceRecord& device, std::string& error);
    // Streaming worker HID failure (v1.1.0): the worker has already
    // stopped itself with no retry. Record it through the same
    // safety path as a failed apply -- motherboard-critical means
    // the whole control halts until the user's explicit reset.
    void reportStreamFailure(const DeviceRecord& device,
                             const std::string& error);
    void setMaxRetries(int retries) { retryPolicy_.maxRetries = retries; }

    // Safety supervisor: halt/trip/issue log yahan se dekho.
    const SafetySupervisor& safety() const { return safety_; }
    bool controlHalted() const { return safety_.halted(); }
    // Sirf user ka pakka reset; khud recovery kabhi nahi.
    bool resetSafetyByUser(bool userConfirmed);
    bool resetDeviceSafetyByUser(const std::string& deviceId, bool userConfirmed);

    // Queued writes (N/RGB safe mode): conflict ya deselect par us device
    // ki queued writes cancel ho jati hain, kabhi bheji nahi jateen.
    // Shutdown par sab queued cancel aur nayi writes refuse.
    bool queueApply(const DeviceRecord& device, const EffectSettings& settings,
                    std::string& error);
    int processQueue(std::string& error);  // kitni writes kamyab huin
    int cancelQueued(const std::string& deviceId);
    int queuedCount(const std::string& deviceId) const;
    void shutdown();
    bool isShutdown() const { return shutdown_; }
private:
    struct QueuedWrite { DeviceRecord device; EffectSettings settings; };
    // Command request banana + jaanch. identityVerified probe ke baad.
    CommandRequest buildRequest(const DeviceRecord& device,
                                const EffectSettings& settings) const;
    // Bilkul ek driver device ko apna kahe to wohi; 0 ya 2+ ho to
    // pehchan pakki nahi, nullptr aur issue record hota hai.
    std::shared_ptr<IDriver> identifyDriver(const DeviceRecord& device,
                                            std::string& error);
    // Galti record + log (waqt ke saath) + queued cancel.
    void reportIssue(const DeviceRecord& device, IssueKind kind,
                     const std::string& message, bool halt = true);
    OwnershipManager& ownership_;
    Logger& logger_;
    std::vector<std::shared_ptr<IDriver>> drivers_;
    std::vector<QueuedWrite> queue_;
    RetryPolicy retryPolicy_;
    SafetySupervisor safety_;
    std::set<std::string> restoreAttemptedAfterHalt_;
    bool shutdown_ = false;
};

} // namespace urgb
