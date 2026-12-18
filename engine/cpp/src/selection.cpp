#include "urgb/selection.hpp"
#include "urgb/errors.hpp"
#include "urgb/safety.hpp"
#include "urgb/ui_model.hpp"

namespace urgb {

bool SelectionManager::selectable(const DeviceRecord& device, std::string& reason) const {
    // Dawood ki pabandi sab se pehle: RAM select disabled, test baaki.
    if (device.category == "ram" || device.connection == "smbus") {
        reason = "RAM selection is disabled until the owner enables it";
        return false;
    }
    // Galti ke baad band control: select bhi nahi, jab tak user pakka
    // reset na kare. Motherboard galti par poori app ka control band hai.
    if (drivers_.controlHalted()) {
        reason = formatError(ErrorCode::ControlHalted,
                             drivers_.safety().haltReason()) +
                 " Review the issue, then reset it yourself.";
        return false;
    }
    if (drivers_.safety().deviceTripped(device.id)) {
        reason = formatError(ErrorCode::SafeMode,
                             "review the issue, then reset it yourself");
        return false;
    }
    auto sm = safeModes_.find(device.id);
    if (sm != safeModes_.end() && sm->second.active) {
        reason = sm->second.unknownOwnership
                     ? "SAFE MODE — ownership could not be determined; use Check Again"
                     : "SAFE MODE — MSI CONFLICT; use Check Again first, then select it yourself";
        return false;
    }
    if (device.status == CompatibilityStatus::DetectedOnly) {
        reason = "Lighting test pending — this device cannot be selected yet";
        return false;
    }
    if (device.status == CompatibilityStatus::Unsupported) {
        reason = "this device is unsupported; no command will ever be sent";
        return false;
    }
    if (device.status == CompatibilityStatus::UnknownHardware) {
        reason = formatError(ErrorCode::IdentityUnverified,
                             "unknown hardware");
        return false;
    }
    if (!mayReceiveCommands(device.status)) {
        reason = std::string("device status is ") + toString(device.status) +
                 "; commands are not allowed";
        return false;
    }
    if (ownership_.hasConflict(device.id)) {
        const ConflictInfo* c = ownership_.conflict(device.id);
        reason = formatError(
            ErrorCode::OwnershipConflict,
            "device is held by " +
                (c ? c->application : std::string("vendor software")) +
                "; it can be selected once ownership is released there, "
                "and the vendor app will not be closed");
        return false;
    }
    return true;
}

bool SelectionManager::activate(const std::string& deviceId, std::string& reason) {
    return ownership_.select(deviceId, reason);
}

void SelectionManager::deactivate(const std::string& deviceId) {
    std::string ignored;
    ownership_.deselect(deviceId, ignored);  // commands foran band
}

void SelectionManager::registerDevices(const std::vector<DeviceRecord>& devices) {
    for (const auto& d : devices) {
        devices_[d.id] = d;
        desired_.try_emplace(d.id, false);
        ownership_.registerDevice(d);
    }
}

HotPlugReport SelectionManager::refresh(const DetectionResult& detection) {
    HotPlugReport report;
    std::map<std::string, bool> wasPresent;
    for (const auto& [id, d] : devices_) wasPresent[id] = d.present;
    std::map<std::string, bool> inScan;
    for (const auto& d : detection.devices) inScan[d.id] = true;

    registerDevices(detection.devices);

    // Jo device is scan mein hai hi nahi woh ghayab hai: purani
    // present/active halat par bharosa karke command nahi jayega.
    for (auto& [id, d] : devices_) {
        if (inScan.count(id) || !d.present) continue;
        d.present = false;
        ownership_.registerDevice(d);
        report.disappeared.push_back(id);
        if (isActive(id)) {
            deactivate(id);
            controlEstablished_[id] = false;
            report.warnings.push_back(
                id + ": scan mein nahi mila, disconnect mana gaya, "
                     "commands band aur ownership release");
            logger_.warn("selection", id + " scan se ghayab, ownership release");
        }
    }
    // Scan mein hai lekin ab selectable nahi raha (status gir gaya,
    // RAM ban gaya, conflict/safe-mode/trip): active ownership foran
    // release, desired tick bhi sirf safe-mode/trip par khatam hota
    // hai (woh raaste desired khud false karte hain).
    for (const auto& d : detection.devices) {
        if (!d.present || !isActive(d.id)) continue;
        std::string reason;
        if (!selectable(d, reason)) {
            deactivate(d.id);
            controlEstablished_[d.id] = false;
            report.warnings.push_back(
                d.id + ": ab selectable nahi (" + reason +
                       "), ownership release");
            logger_.warn("selection", d.id + " selectable nahi raha: " + reason);
        }
    }

    for (const auto& d : detection.devices) {
        bool before = wasPresent.count(d.id) && wasPresent[d.id];
        if (d.present && !before) {
            report.appeared.push_back(d.id);
            // Disconnect recovery: desired tick yaad tha to ownership wapas.
            // Safe mode mein khud recover kabhi nahi; user select karega.
            if (isDesired(d.id) && !isActive(d.id) && !safeMode(d.id)) {
                std::string reason;
                if (selectable(d, reason) && activate(d.id, reason)) {
                    report.recovered.push_back(d.id);
                    logger_.info("selection", d.id + " wapas laga, ownership recover ho gayi");
                } else {
                    report.warnings.push_back(d.id + ": reconnected but not selected: " + reason);
                }
            }
        } else if (!d.present && before) {
            report.disappeared.push_back(d.id);
            if (isActive(d.id)) {
                // Device gaya: commands band, ownership release. Restore ki
                // koshish nahi (device hai hi nahi), desired tick yaad rehta hai.
                deactivate(d.id);
                report.warnings.push_back(
                    d.id + ": disconnect ho gaya, commands band aur ownership release; "
                           "tick yaad hai, wapas lagne par recover hoga");
                logger_.warn("selection", d.id + " disconnect, ownership release");
            }
        }
    }
    return report;
}

bool SelectionManager::select(const std::string& deviceId, std::string& reason) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) { reason = "unknown device"; return false; }
    if (!selectable(it->second, reason)) return false;
    if (!it->second.present) {
        reason = formatError(ErrorCode::DeviceNotDetected,
                             "connect it first, then select");
        return false;
    }
    if (!activate(deviceId, reason)) return false;
    desired_[deviceId] = true;
    everSelected_[deviceId] = true;
    controlEstablished_[deviceId] = false;  // write kamyab honay par hi CONTROL ACTIVE
    logger_.info("selection", deviceId + " select, ownership mil gayi, global sync mein shamil");
    return true;
}

bool SelectionManager::deselect(const std::string& deviceId, std::string& warning) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) { warning = "unknown device"; return false; }
    bool wasActive = isActive(deviceId);
    desired_[deviceId] = false;
    drivers_.cancelQueued(deviceId);  // pending writes cancel, kabhi nahi jayengi
    deactivate(deviceId);  // pehle commands band + ownership release
    controlEstablished_[deviceId] = false;
    if (!wasActive) return true;  // kuch chal hi nahi raha tha, chhedna nahi
    RestorationState r = attemptRestore(it->second, wasActive);
    restorations_[deviceId] = r;
    if (r == RestorationState::Confirmed) {
        logger_.info("selection", deviceId + " deselect, previous/default lighting restore ho gayi");
        return true;
    }
    warning = r == RestorationState::Unsupported
                  ? "previous lighting restoration is device par supported nahi; "
                    "lighting jaisi hai waisi chhod di hai, off ya reset nahi kiya"
                  : "lighting restore nahi ho saki, confirm nahi hua; "
                    "lighting jaisi hai waisi rahegi, reset nahi hoga";
    logger_.warn("selection", deviceId + " deselect: " + warning);
    return true;
}

SelectionReport SelectionManager::applyTo(const std::vector<std::string>& ids, bool on) {
    SelectionReport report;
    for (const auto& id : ids) {
        if (on) {
            if (isDesired(id) && isActive(id)) continue;
            std::string reason;
            if (select(id, reason)) report.changed.push_back(id);
            else report.refused.push_back(id + ": " + reason);
        } else {
            if (!isDesired(id) && !isActive(id)) continue;
            std::string warning;
            if (deselect(id, warning)) {
                report.changed.push_back(id);
                if (!warning.empty()) report.warnings.push_back(id + ": " + warning);
            } else {
                report.refused.push_back(id + ": " + warning);
            }
        }
    }
    return report;
}

SelectionReport SelectionManager::selectAll() {
    std::vector<std::string> ids;
    for (const auto& [id, d] : devices_) ids.push_back(id);
    return applyTo(ids, true);
}

SelectionReport SelectionManager::deselectAll() {
    std::vector<std::string> ids;
    for (const auto& [id, d] : devices_) ids.push_back(id);
    return applyTo(ids, false);
}

SelectionReport SelectionManager::selectCategory(const std::string& category) {
    std::vector<std::string> ids;
    for (const auto& [id, d] : devices_)
        if (d.category == category) ids.push_back(id);
    return applyTo(ids, true);
}

SelectionReport SelectionManager::deselectCategory(const std::string& category) {
    std::vector<std::string> ids;
    for (const auto& [id, d] : devices_)
        if (d.category == category) ids.push_back(id);
    return applyTo(ids, false);
}

bool SelectionManager::isDesired(const std::string& deviceId) const {
    auto it = desired_.find(deviceId);
    return it != desired_.end() && it->second;
}

bool SelectionManager::isActive(const std::string& deviceId) const {
    return ownership_.isSelected(deviceId);
}

DeviceSelectionView SelectionManager::view(const std::string& deviceId) const {
    DeviceSelectionView v;
    v.deviceId = deviceId;
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) {
        v.reason = "unknown device";
        return v;
    }
    v.category = it->second.category;
    v.displayName = genericDisplayName(v.category);
    v.status = it->second.status;
    v.present = it->second.present;
    v.desired = isDesired(deviceId) ? SelectionState::On : SelectionState::Off;
    v.active = isActive(deviceId);
    std::string reason;
    v.selectable = selectable(it->second, reason) && it->second.present;
    if (!v.selectable)
        v.reason = reason.empty()
                       ? formatError(ErrorCode::DeviceNotDetected)
                       : reason;
    v.inGlobalSync = v.active && ownership_.mayWrite(deviceId) &&
                     !drivers_.controlHalted() &&
                     !drivers_.safety().deviceTripped(deviceId);
    v.state = deviceState(deviceId);
    if (const SafeModeInfo* sm = safeMode(deviceId)) v.safeMode = *sm;
    v.restoration = restorationState(deviceId);
    v.controlHalted = drivers_.controlHalted();
    if (const SafetyIssue* issue = drivers_.safety().lastIssue())
        if (issue->deviceId == deviceId) v.safetyIssue = formatIssue(*issue);
    return v;
}

std::vector<DeviceSelectionView> SelectionManager::views() const {
    std::vector<DeviceSelectionView> out;
    for (const auto& [id, d] : devices_) out.push_back(view(id));
    return out;
}

std::vector<std::string> SelectionManager::globalSyncDevices() const {
    std::vector<std::string> out;
    if (drivers_.controlHalted()) return out;  // poora control band hai
    for (const auto& [id, d] : devices_)
        if (isActive(id) && d.present && ownership_.mayWrite(id) &&
            !drivers_.safety().deviceTripped(id))
            out.push_back(id);
    return out;
}

void SelectionManager::saveSelection(Profile& profile) const {
    for (const auto& [id, d] : devices_) {
        // Sirf selection state likho; maujooda effect settings nahi chhedo.
        profile.devices[id].selected = isDesired(id);
    }
}

SelectionReport SelectionManager::restoreSelection(const Profile& profile) {
    SelectionReport report;
    // Profile ki selection bilkul waisi lagti hai: jo profile mein
    // selected nahi hai woh pehle se active ho to deselect hoga,
    // warna purana profile aadha laga reh jayega.
    std::vector<std::string> ids;
    for (const auto& [id, d] : devices_) ids.push_back(id);
    for (const auto& id : ids) {
        auto entry = profile.devices.find(id);
        bool want = entry != profile.devices.end() && entry->second.selected;
        if (!want && (isDesired(id) || isActive(id))) {
            std::string warning;
            if (deselect(id, warning)) {
                report.changed.push_back(id);
                if (!warning.empty())
                    report.warnings.push_back(id + ": " + warning);
            }
        }
    }
    for (const auto& [id, entry] : profile.devices) {
        if (!entry.selected) continue;
        auto it = devices_.find(id);
        if (it == devices_.end()) {
            report.refused.push_back(id + ": in profile but device not recognised");
            continue;
        }
        std::string reason;
        if (!selectable(it->second, reason)) {
            // RAM/keyboard/mouse/unknown profile se bhi select nahi honge.
            desired_[id] = false;
            report.refused.push_back(id + ": " + reason);
            continue;
        }
        if (!it->second.present) {
            desired_[id] = true;
            report.pending.push_back(id + ": tick remembered, activates when the device is connected");
            continue;
        }
        if (activate(id, reason)) {
            desired_[id] = true;
            everSelected_[id] = true;
            controlEstablished_[id] = false;
            report.changed.push_back(id);
        } else {
            // Activate fail ho to desired tick bhi nahi rehta: baad mein
            // hot-plug par khud ownership milna explicit selection ke
            // baghair auto-resume hoga.
            desired_[id] = false;
            report.refused.push_back(id + ": " + reason);
        }
    }
    return report;
}

void SelectionManager::noteConflict(ConflictInfo conflict) {
    std::string deviceId = conflict.deviceId;
    drivers_.cancelQueued(deviceId);  // queued writes kabhi nahi jayengi
    ownership_.setConflict(std::move(conflict));  // active ownership release
    controlEstablished_[deviceId] = false;
    logger_.warn("selection", deviceId + " par vendor conflict, commands band, "
                                         "read-only; vendor app band nahi ki");
}

void SelectionManager::clearConflict(const std::string& deviceId) {
    // SAFE MODE wala band sirf Check Again / user reset se khulta hai,
    // conflict clear karne se nahi.
    if (safeMode(deviceId)) {
        logger_.warn("safety", deviceId +
                                   " SAFE MODE mein hai; conflict clear "
                                   "se band nahi khulega");
        return;
    }
    ownership_.clearConflict(deviceId);
}

// --- N/RGB Motherboard Lighting Service safe mode ---

RestorationState SelectionManager::attemptRestore(const DeviceRecord& device, bool wasActive) {
    if (!device.saveRestoreSupport) return RestorationState::Unsupported;
    if (!wasActive || !device.present) return RestorationState::Unconfirmed;
    std::string error;
    // Restore ownership release ke baad hota hai; driver seedha bulaya jata
    // hai kyunki ye firmware/default par wapas le jana hai, nayi lighting
    // command nahi. Kamyabi par hi Confirmed.
    return drivers_.restore(device, error) ? RestorationState::Confirmed
                                            : RestorationState::Unconfirmed;
}

void SelectionManager::enterSafeMode(const std::string& deviceId, OwnershipEvidence evidence,
                                     const std::string& application) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) return;
    bool wasActive = isActive(deviceId);
    int cancelled = drivers_.cancelQueued(deviceId);  // queued writes cancel
    desired_[deviceId] = false;  // deselected rahega; user dobara select karega
    deactivate(deviceId);        // writes band + ownership release
    controlEstablished_[deviceId] = false;
    ConflictInfo conflict;
    conflict.application = application;
    conflict.deviceId = deviceId;
    conflict.reason = toString(evidence);
    conflict.currentOwner = evidence == OwnershipEvidence::UnknownOwnership ? "unknown" : "vendor";
    conflict.resolution = "Check Again; vendor app band nahi ki jayegi";
    ownership_.setConflict(conflict);
    SafeModeInfo info;
    info.active = true;
    info.unknownOwnership = evidence == OwnershipEvidence::UnknownOwnership;
    info.application = application;
    info.reason = toString(evidence);
    info.cancelledWrites = cancelled;
    (void)wasActive;
    // Vendor-owned / unknown ownership mein device hamara nahi hai:
    // restore bhi ek write hai, woh bhi nahi jayegi. Restoration
    // sachhai se Unconfirmed/Unsupported rahegi, Confirmed kabhi nahi.
    info.restoration = it->second.saveRestoreSupport
                           ? RestorationState::Unconfirmed
                           : RestorationState::Unsupported;
    restorations_[deviceId] = info.restoration;
    safeModes_[deviceId] = info;
    logger_.warn("safe-mode", deviceId + " SAFE MODE (" + info.reason + "), " +
                                  std::to_string(cancelled) +
                                  " queued writes cancel, ownership release, restoration " +
                                  toString(info.restoration) +
                                  "; vendor app ko haath nahi lagaya");
}

DeviceUiState SelectionManager::assessOwnership(const std::string& deviceId,
                                                OwnershipEvidence evidence,
                                                const std::string& application) {
    if (!devices_.count(deviceId)) return DeviceUiState::UnknownOwnership;
    switch (evidence) {
        case OwnershipEvidence::VendorAppRunningOnly:
            // Motherboard Lighting Service chal raha hona conflict ka saboot nahi hai.
            logger_.info("safe-mode", deviceId + ": " + application +
                                          " chal raha hai, ye conflict ka saboot nahi; "
                                          "koi action nahi");
            break;
        case OwnershipEvidence::VerifiedFree:
            // Safe mode mein hon to bhi khud ownership wapas nahi; pehle
            // Check Again, phir user khud select karega.
            break;
        case OwnershipEvidence::VerifiedVendorOwned:
        case OwnershipEvidence::ExclusiveAccessConflict:
        case OwnershipEvidence::UnknownOwnership:
            enterSafeMode(deviceId, evidence, application);
            break;
    }
    return deviceState(deviceId);
}

bool SelectionManager::checkAgain(const std::string& deviceId, OwnershipEvidence evidence) {
    // Galti wala band Check Again se nahi khulta; user ka pakka reset
    // lazmi hai (resetSafety). Khud recovery kabhi nahi.
    if (drivers_.controlHalted() ||
        drivers_.safety().deviceTripped(deviceId)) {
        logger_.warn("safety", deviceId +
                                   " Check Again se band nahi khulega; "
                                   "issue dekho, phir khud reset karo");
        return false;
    }
    const SafeModeInfo* sm = safeMode(deviceId);
    if (!sm) {
        // Safe mode nahi lekin Check Again par asal conflict ka
        // saboot mila hai to device safe mode mein jayega; sirf
        // "true" keh kar conflict chhupaya nahi jayega.
        if (evidence == OwnershipEvidence::VerifiedVendorOwned ||
            evidence == OwnershipEvidence::ExclusiveAccessConflict ||
            evidence == OwnershipEvidence::UnknownOwnership) {
            enterSafeMode(deviceId, evidence, "Motherboard Lighting Service");
            return false;
        }
        if (evidence == OwnershipEvidence::VerifiedFree &&
            ownership_.hasConflict(deviceId)) {
            // noteConflict wala record verified-free par saaf hota
            // hai, lekin device deselected hi rehta hai.
            ownership_.clearConflict(deviceId);
            desired_[deviceId] = false;
            deactivate(deviceId);
        }
        // VendorAppRunningOnly: conflict ka saboot nahi, lekin
        // maujooda conflict record saaf karne ka saboot bhi nahi.
        if (evidence == OwnershipEvidence::VendorAppRunningOnly &&
            ownership_.hasConflict(deviceId))
            return false;
        return true;
    }
    if (evidence != OwnershipEvidence::VerifiedFree) {
        logger_.warn("safe-mode", deviceId + " Check Again: ownership abhi bhi saaf nahi (" +
                                      toString(evidence) + "), SAFE MODE barqarar");
        return false;
    }
    safeModes_.erase(deviceId);
    ownership_.clearConflict(deviceId);
    desired_[deviceId] = false;  // deselected hi rahega, MSI settings overwrite nahi
    logger_.info("safe-mode", deviceId +
                                  " conflict khatam, SAFE MODE khatam; device deselected hai, "
                                  "user khud select kare to control milega");
    return true;
}

const SafeModeInfo* SelectionManager::safeMode(const std::string& deviceId) const {
    auto it = safeModes_.find(deviceId);
    return (it != safeModes_.end() && it->second.active) ? &it->second : nullptr;
}

RestorationState SelectionManager::restorationState(const std::string& deviceId) const {
    auto it = restorations_.find(deviceId);
    return it == restorations_.end() ? RestorationState::Unconfirmed : it->second;
}

void SelectionManager::enterErrorSafeMode(const std::string& deviceId,
                                          const std::string& issueMessage,
                                          bool attemptRestoreFlag) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) return;
    bool wasActive = isActive(deviceId);
    int cancelled = drivers_.cancelQueued(deviceId);
    desired_[deviceId] = false;
    deactivate(deviceId);  // commands band + ownership release
    controlEstablished_[deviceId] = false;
    SafeModeInfo info;
    info.active = true;
    info.application = "N/RGB safety";
    info.reason = issueMessage;
    bool mobo = isMotherboardCritical(it->second.category, it->second.connection);
    info.title = mobo && drivers_.controlHalted()
                     ? "CONTROL STOPPED — MOTHERBOARD SAFETY"
                     : "SAFE MODE — ISSUE DETECTED";
    info.cancelledWrites = cancelled;
    // Purani roshni wapas ki ek koshish, sirf jab pehchan pakki ho aur
    // conflict ka shak na ho. Warna saaf Unconfirmed/Unsupported.
    if (attemptRestoreFlag && wasActive) {
        info.restoration = attemptRestore(it->second, wasActive);
    } else if (!it->second.saveRestoreSupport) {
        info.restoration = RestorationState::Unsupported;
    } else {
        info.restoration = RestorationState::Unconfirmed;
    }
    restorations_[deviceId] = info.restoration;
    safeModes_[deviceId] = info;
    logger_.error("safety", deviceId + " SAFE MODE (galti): " + issueMessage +
                                " | RGB restoration: " +
                                toString(info.restoration) +
                                " | dobara koshish nahi hogi, user reset kare");
}

void SelectionManager::noteStreamFailure(const std::string& deviceId,
                                         const std::string& error) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) return;
    drivers_.reportStreamFailure(it->second, error);
    enterErrorSafeMode(deviceId,
                       "streaming write fail: " + error +
                           " -- stream band, dobara koshish nahi hogi",
                       /*attemptRestoreFlag=*/false);
}

bool SelectionManager::applyEffect(const std::string& deviceId, const EffectSettings& settings,
                                   std::string& error) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) { error = "unknown device"; return false; }
    if (safeMode(deviceId)) {
        error = formatError(ErrorCode::SafeMode,
                            "writes stopped; review the issue, then "
                            "reset it yourself");
        return false;
    }
    if (drivers_.apply(it->second, settings, error)) {
        controlEstablished_[deviceId] = true;  // asal write kamyab
        return true;
    }
    // Galti ho gayi. Hifazati refuse (ownership/status/RAM gate) par
    // command gaya hi nahi tha, safe mode nahi; baaki har galti par
    // device foran SAFE MODE mein, ownership release.
    const SafetyIssue* issue = drivers_.safety().lastIssue();
    bool tripped = drivers_.safety().deviceTripped(deviceId) ||
                   drivers_.controlHalted();
    if (tripped && issue && issue->deviceId == deviceId) {
        // Pehchan/conflict/ownership shak ho to restore command bhi
        // nahi jayega; baaki mein purani roshni ki ek koshish hogi.
        bool restoreSafe = issue->kind != IssueKind::IdentityUncertain &&
                           issue->kind != IssueKind::Conflict &&
                           issue->kind != IssueKind::OwnershipDoubt &&
                           issue->kind != IssueKind::DeviceGone;
        std::string issueMessage = issue->message;
        enterErrorSafeMode(deviceId, issueMessage, restoreSafe);
        error = issueMessage + " | RGB restoration: " +
                toString(restorations_[deviceId]) +
                (drivers_.controlHalted()
                     ? " | ALL CONTROL STOPPED (motherboard safety)"
                     : " | control stopped for this device") +
                "; no retry will be attempted";
    } else if (drivers_.controlHalted()) {
        // Motherboard galti par poora control band hai: is device ki
        // ownership bhi release, koi command nahi jayegi.
        std::string haltMessage = drivers_.safety().haltReason();
        enterErrorSafeMode(deviceId, haltMessage, false);
        error = formatError(ErrorCode::ControlHalted, haltMessage) +
                " | RGB restoration: " + toString(restorations_[deviceId]) +
                "; no retry will be attempted";
    }
    return false;
}

bool SelectionManager::restoreEffect(const std::string& deviceId,
                                     std::string& error) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) { error = "unknown device"; return false; }
    if (safeMode(deviceId)) {
        error = formatError(ErrorCode::SafeMode, "writes stopped");
        return false;
    }
    if (drivers_.restore(it->second, error)) {
        controlEstablished_[deviceId] = false;
        restorations_[deviceId] = RestorationState::Confirmed;
        return true;
    }
    return false;
}

bool SelectionManager::resetSafety(const std::string& deviceId,
                                   bool userConfirmed,
                                   OwnershipEvidence evidence) {
    if (!userConfirmed) {
        logger_.warn("safety", deviceId +
                                   " reset refuse: user ka pakka reset "
                                   "nahi mila, band barqarar");
        return false;
    }
    // Vendor conflict ka saboot ho to reset nahi; sirf command galti
    // wala band user ke pakke reset par khul sakta hai jab conflict ka
    // koi record na ho. Ownership pakki free ho to hamesha theek hai.
    if (evidence == OwnershipEvidence::VerifiedVendorOwned ||
        evidence == OwnershipEvidence::ExclusiveAccessConflict ||
        (evidence != OwnershipEvidence::VerifiedFree &&
         ownership_.hasConflict(deviceId))) {
        logger_.warn("safety", deviceId +
                                   " reset refuse: ownership pakki free "
                                   "nahi (" +
                                   toString(evidence) + "), band barqarar");
        return false;
    }
    if (drivers_.controlHalted()) {
        if (!drivers_.resetSafetyByUser(true)) return false;
    } else if (!drivers_.resetDeviceSafetyByUser(deviceId, true)) {
        return false;
    }
    safeModes_.erase(deviceId);
    ownership_.clearConflict(deviceId);
    desired_[deviceId] = false;  // deselected hi rahega, khud select karo
    logger_.info("safety", deviceId +
                               " user reset par band khatam; device "
                               "deselected hai, khud select karna hoga");
    return true;
}

std::string SelectionManager::lastSafetyIssue() const {
    const SafetyIssue* issue = drivers_.safety().lastIssue();
    return issue ? formatIssue(*issue) : std::string();
}

DeviceUiState SelectionManager::deviceState(const std::string& deviceId) const {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) return DeviceUiState::UnknownOwnership;
    const DeviceRecord& d = it->second;
    if (const SafeModeInfo* sm = safeMode(deviceId))
        return sm->unknownOwnership ? DeviceUiState::UnknownOwnership
                                    : DeviceUiState::SafeMode;
    if (!d.present) return DeviceUiState::Disconnected;
    if (d.status == CompatibilityStatus::Unsupported ||
        d.status == CompatibilityStatus::UnknownHardware)
        return DeviceUiState::Unsupported;
    if (ownership_.hasConflict(deviceId)) return DeviceUiState::ConflictDetected;
    if (isActive(deviceId)) {
        auto ce = controlEstablished_.find(deviceId);
        return (ce != controlEstablished_.end() && ce->second)
                   ? DeviceUiState::ControlActive
                   : DeviceUiState::Selected;
    }
    if (isDesired(deviceId)) return DeviceUiState::Selected;  // pending
    auto es = everSelected_.find(deviceId);
    if (es != everSelected_.end() && es->second)
        return restorationState(deviceId) == RestorationState::Confirmed
                   ? DeviceUiState::DefaultFirmwareControl
                   : DeviceUiState::Deselected;
    return DeviceUiState::Detected;
}

} // namespace urgb
