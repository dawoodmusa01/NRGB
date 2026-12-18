#pragma once
#include "urgb/config.hpp"
#include "urgb/conflict.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_state.hpp"
#include "urgb/driver.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include <map>
#include <string>
#include <vector>

namespace urgb {

// Stage 3 — Device Selection System (spec ka lazmi core feature).
//
// Har detected device ki saaf ON/OFF halat hai, ambiguous state nahi:
//   desired  = user ne tick lagaya hai (profile mein save hota hai)
//   active   = ownership asal mein hamare paas hai, commands ja sakte hain
// Device disconnect ho jaye to active foran band ho jata hai lekin desired
// yaad rehta hai; wapas lagne par ownership khud dobara mil jati hai
// (disconnect recovery), basharte ke conflict na ho.
//
// Pabandiyan code mein hain, sirf UI mein nahi:
// - RAM (category "ram" / connection "smbus") select hamesha disabled hai
//   jab tak Dawood khud na kahe; status badal bhi jaye to ye gate rehta hai.
// - DETECTED ONLY (mouse, write test baaki), UNSUPPORTED (keyboard) aur
//   UNKNOWN HARDWARE kabhi select nahi hote, command kabhi nahi jata.
// - Deselect par commands pehle band, phir ownership release, phir restore
//   jahan supported ho. Lighting bila wajah off nahi hoti, device reset ya
//   firmware erase kabhi nahi. Restore supported na ho to saaf warning.
// - Kisi vendor app (Motherboard Lighting Service samet) ko terminate/disable/uninstall
//   karne ka koi raasta is module mein hai hi nahi.

enum class SelectionState { Off, On };

struct DeviceSelectionView {
    std::string deviceId;
    std::string displayName;  // generic UI naam, model naam kabhi nahi
    std::string category;
    CompatibilityStatus status = CompatibilityStatus::UnknownHardware;
    bool present = false;
    SelectionState desired = SelectionState::Off;  // user ka tick
    bool active = false;                           // ownership hamare paas
    bool selectable = false;                       // tick lag sakta hai ya nahi
    std::string reason;                            // selectable na ho to wajah
    bool inGlobalSync = false;                     // active + likh sakte hain
    DeviceUiState state = DeviceUiState::Detected; // N/RGB blueprint state
    SafeModeInfo safeMode;                         // safe mode ho to tafseel
    RestorationState restoration = RestorationState::Unconfirmed;
    // Safety: galti hui ho to saaf issue message; motherboard galti par
    // controlHalted=true, poori app ka control band hai.
    std::string safetyIssue;
    bool controlHalted = false;
};

struct SelectionReport {
    std::vector<std::string> changed;    // jin ki halat badli
    std::vector<std::string> refused;    // "id: wajah"
    std::vector<std::string> warnings;   // "id: warning" (masalan restore nahi)
    std::vector<std::string> pending;    // desired ON lekin device laga nahi
};

struct HotPlugReport {
    std::vector<std::string> appeared;
    std::vector<std::string> disappeared;
    std::vector<std::string> recovered;  // wapas lag kar ownership mil gayi
    std::vector<std::string> warnings;
};

// Thread-affinity: ye manager single-thread (UI thread) ke liye hai;
// doosre thread se bulana ho to caller bahar se serialize kare.
// Logger is ke bar-aks thread-safe hai.
class SelectionManager {
public:
    SelectionManager(OwnershipManager& ownership, DriverManager& drivers, Logger& logger)
        : ownership_(ownership), drivers_(drivers), logger_(logger) {}

    // Detection result ko register/update karo. Pehli dafa bhi yehi raasta
    // hai (automatic detection), baad ki har scan hot-plug diff deti hai.
    HotPlugReport refresh(const DetectionResult& detection);
    void registerDevices(const std::vector<DeviceRecord>& devices);

    bool select(const std::string& deviceId, std::string& reason);
    bool deselect(const std::string& deviceId, std::string& warning);
    SelectionReport selectAll();
    SelectionReport deselectAll();
    SelectionReport selectCategory(const std::string& category);
    SelectionReport deselectCategory(const std::string& category);

    DeviceSelectionView view(const std::string& deviceId) const;
    std::vector<DeviceSelectionView> views() const;
    std::vector<std::string> globalSyncDevices() const;
    bool isDesired(const std::string& deviceId) const;
    bool isActive(const std::string& deviceId) const;

    // Selection profile mein save / last selection restore. Restore par jo
    // device laga hi nahi wo pending rehta hai, jhooti active halat nahi.
    void saveSelection(Profile& profile) const;
    SelectionReport restoreSelection(const Profile& profile);

    // Vendor conflict aaye to active ownership foran chhod do (desired tick
    // yaad rehta hai); vendor app ko haath nahi lagta.
    void noteConflict(ConflictInfo conflict);
    void clearConflict(const std::string& deviceId);

    // --- N/RGB Motherboard Lighting Service safe mode ---
    // Ownership evidence ki jaanch. Sirf Motherboard Lighting Service chal raha hona
    // conflict nahi. Asal conflict (verified vendor-owned ya
    // exclusive-access error) ya unknown ownership par device SAFE MODE
    // mein jata hai: writes band, queued cancel, ownership release,
    // restore koshish, controls disable, baaki devices chalte rahen.
    // Wapas aane wali state device ki nayi halat hai.
    DeviceUiState assessOwnership(const std::string& deviceId, OwnershipEvidence evidence,
                                  const std::string& application = "Motherboard Lighting Service");
    // "Check Again": conflict khatam ho to safe mode khatam, lekin device
    // deselected hi rehta hai; user khud dobara select karega. Khud
    // ownership wapas kabhi nahi li jati.
    bool checkAgain(const std::string& deviceId, OwnershipEvidence evidence);
    // Check Again asal platform facts ke saath: evidence core
    // evidenceFromFacts se banta hai, UI ko Unknown par atka nahi
    // rehna padta jahan facts maujood hon. Unknown par write phir
    // bhi kabhi nahi, aur free honay par bhi device deselected hi
    // rehta hai (explicit select lazmi).
    bool checkAgainWithFacts(const std::string& deviceId,
                             const OwnershipProbeFacts& facts) {
        return checkAgain(deviceId, evidenceFromFacts(facts));
    }
    DeviceUiState assessOwnershipWithFacts(const std::string& deviceId,
                                           const OwnershipProbeFacts& facts,
                                           const std::string& application =
                                               "Motherboard Lighting Service") {
        return assessOwnership(deviceId, evidenceFromFacts(facts), application);
    }
    const SafeModeInfo* safeMode(const std::string& deviceId) const;
    DeviceUiState deviceState(const std::string& deviceId) const;
    RestorationState restorationState(const std::string& deviceId) const;
    // Effect apply karo; kamyab write par hi CONTROL ACTIVE banta hai.
    // Galti ho to device foran SAFE MODE mein: commands band, queued
    // cancel, ownership release, purani roshni wapas ki ek koshish
    // (jahan pehchan pakki ho), warna restoration confirm nahi likha
    // aayega. Motherboard galti par poora control halt ho jata hai.
    bool applyEffect(const std::string& deviceId, const EffectSettings& settings,
                     std::string& error);
    // Firmware restore (driver restore path, never streamed).
    bool restoreEffect(const std::string& deviceId, std::string& error);
    // Streaming HID failure reported by the driver worker: halt via
    // the safety supervisor and enter error safe mode with NO
    // restore attempt (the transport just failed; sending more
    // commands would be a retry). Called on the protocol thread,
    // never from the worker itself.
    void noteStreamFailure(const std::string& deviceId,
                           const std::string& error);
    // Galti ke baad control sirf user ke pakke reset par wapas milta
    // hai, aur ownership pakki free ho tab hi. Device deselected hi
    // rehta hai; user khud dobara select karega.
    bool resetSafety(const std::string& deviceId, bool userConfirmed,
                     OwnershipEvidence evidence);
    bool controlHalted() const { return drivers_.controlHalted(); }
    std::string lastSafetyIssue() const;

private:
    bool selectable(const DeviceRecord& device, std::string& reason) const;
    bool activate(const std::string& deviceId, std::string& reason);
    void deactivate(const std::string& deviceId);  // commands band, restore nahi
    SelectionReport applyTo(const std::vector<std::string>& ids, bool on);

    OwnershipManager& ownership_;
    DriverManager& drivers_;
    Logger& logger_;
    void enterSafeMode(const std::string& deviceId, OwnershipEvidence evidence,
                       const std::string& application);
    // Command galti wala safe mode. attemptRestore=false ho to restore
    // command bhi nahi jata (pehchan/conflict ka shak ho to).
    void enterErrorSafeMode(const std::string& deviceId,
                            const std::string& issueMessage,
                            bool attemptRestore);
    RestorationState attemptRestore(const DeviceRecord& device, bool wasActive);

    std::map<std::string, DeviceRecord> devices_;
    std::map<std::string, bool> desired_;
    std::map<std::string, SafeModeInfo> safeModes_;
    std::map<std::string, RestorationState> restorations_;
    std::map<std::string, bool> controlEstablished_;  // asal write kamyab hua
    std::map<std::string, bool> everSelected_;
};

} // namespace urgb
