#include "urgb/conflict.hpp"
#include <algorithm>
#include <cctype>

namespace urgb {
namespace {

std::string normalize(std::string s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    size_t e = s.find_last_not_of(" \t\r\n");
    s = b == std::string::npos ? "" : s.substr(b, e - b + 1);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    if (s.size() > 4 && s.substr(s.size() - 4) == ".exe") s.resize(s.size() - 4);
    return s;
}

} // namespace

const std::vector<VendorAppInfo>& vendorAppCatalogue() {
    // Naam pehchan ke liye hain; kisi ko band/disable/uninstall karne ka
    // koi raasta is module mein nahi hai.
    static const std::vector<VendorAppInfo> apps = {
        {"MSI Center", "MSI", {"MSI Center", "MSICenter", "MSI_Central_Service"},
         {"MSI_Central_Service"}, {"motherboard", "gpu"}},
        {"Mystic Light", "MSI", {"MysticLight", "LEDKeeper2", "LightKeeperService"},
         {"LightKeeperService"}, {"motherboard", "gpu"}},
        {"Armoury Crate", "ASUS", {"ArmouryCrate", "ArmouryCrate.Service"},
         {"ArmouryCrateService"}, {"motherboard", "gpu", "keyboard", "mouse"}},
        {"ASUS Aura Services", "ASUS", {"LightingService", "AuraService"},
         {"LightingService"}, {"motherboard", "gpu"}},
        {"Gigabyte Control Center", "Gigabyte", {"GCC", "GigabyteControlCenter"},
         {"GCCService"}, {"motherboard", "gpu"}},
        {"RGB Fusion", "Gigabyte", {"RGBFusion", "RGBFusion2"},
         {"RGBFusionService"}, {"motherboard", "gpu"}},
        {"ASRock Polychrome", "ASRock", {"PolychromeRGB", "ASRRGBLED"},
         {"ASRockPolychromeService"}, {"motherboard"}},
        {"iCUE", "Corsair", {"iCUE", "CorsairService"},
         {"CorsairService"}, {"keyboard", "mouse", "fan"}},
        {"G HUB", "Logitech", {"lghub", "lghub_agent", "LGHUBUpdaterService"},
         {"LGHUBUpdaterService"}, {"keyboard", "mouse"}},
        {"Synapse", "Razer", {"Razer Synapse", "RazerAppEngine", "RazerCentralService"},
         {"RazerCentralService"}, {"keyboard", "mouse"}},
        {"SteelSeries GG", "SteelSeries", {"SteelSeriesGG", "SteelSeriesEngine"},
         {"SteelSeriesGGUpdateService"}, {"keyboard", "mouse"}},
        {"MasterPlus+", "Cooler Master", {"MasterPlus", "MasterPlusPlus"},
         {}, {"keyboard", "mouse", "fan"}},
        {"NZXT CAM", "NZXT", {"NZXT CAM", "NZXT.CAM"},
         {"NZXT CAM Service"}, {"fan", "motherboard"}},
        {"Windows Dynamic Lighting", "Microsoft", {"DynamicLighting"},
         {}, {"keyboard", "mouse", "motherboard"}},
        // Companion apps: RGB nahi chalatin, is liye conflict kabhi nahi.
        // Dawood ki khaas hidayat: MSI Afterburner ke saath bilkul
        // conflict na ho — app us ke saath chalegi, usay band nahi
        // karegi, us ke sensors/GPU settings ko haath nahi lagayegi.
        {"MSI Afterburner", "MSI",
         {"MSIAfterburner", "MSIAfterburner64"}, {}, {"gpu"}, false,
         "monitoring/overclock app hai, RGB nahi chalata; saath chal sakta hai"},
        {"RivaTuner Statistics Server", "MSI",
         {"RTSS", "RTSSHooksLoader", "RTSSHooksLoader64"}, {}, {"gpu"}, false,
         "Afterburner ka overlay saathi hai, RGB nahi chalata; "
         "N/RGB apna overlay nahi banati"},
    };
    return apps;
}

const VendorAppInfo* findVendorAppByProcess(const std::string& processOrService) {
    std::string want = normalize(processOrService);
    if (want.empty()) return nullptr;
    for (const auto& app : vendorAppCatalogue()) {
        for (const auto& p : app.processes)
            if (normalize(p) == want) return &app;
        for (const auto& s : app.services)
            if (normalize(s) == want) return &app;
    }
    return nullptr;
}
const VendorAppInfo* findVendorAppByName(const std::string& name) {
    std::string want = normalize(name);
    for (const auto& app : vendorAppCatalogue())
        if (normalize(app.name) == want) return &app;
    return nullptr;
}

OwnershipEvidence evidenceFromFacts(const OwnershipProbeFacts& facts) {
    if (facts.exclusiveAccessError)
        return OwnershipEvidence::ExclusiveAccessConflict;
    if (facts.backendReportsVendorOwned)
        return OwnershipEvidence::VerifiedVendorOwned;
    if (facts.backendReportsFree)
        return OwnershipEvidence::VerifiedFree;
    if (!facts.vendorAppRunning && !facts.vendorServiceRunning &&
        facts.identityProbeResponded)
        return OwnershipEvidence::VerifiedFree;
    if (facts.vendorAppRunning || facts.vendorServiceRunning)
        return OwnershipEvidence::VendorAppRunningOnly;
    return OwnershipEvidence::UnknownOwnership;
}

bool isCompanionApp(const std::string& processOrService) {
    const VendorAppInfo* app = findVendorAppByProcess(processOrService);
    return app != nullptr && !app->controlsRgb;
}

const char* toString(ConflictVerdict v) {
    switch (v) {
        case ConflictVerdict::NoConflict: return "no conflict";
        case ConflictVerdict::RunningOnlyNotConflict:
            return "vendor app running only - not a conflict";
        case ConflictVerdict::CompanionAppNotConflict:
            return "companion app (no RGB control) - not a conflict";
        case ConflictVerdict::ConflictReadOnly: return "conflict - device read-only";
        case ConflictVerdict::UnknownOwnershipReadOnly:
            return "unknown ownership - device read-only";
    }
    return "unknown ownership - device read-only";
}

ConflictVerdict ConflictManager::observe(const ConflictObservation& obs) {
    // Companion (non-RGB) app, masalan MSI Afterburner: ye RGB device
    // ki malik ho hi nahi sakti, is liye is ke naam par aayi koi bhi
    // observation device ko read-only nahi karegi. Maujooda asal
    // conflict record bhi is se saaf nahi hota — woh sirf verified
    // free saboot se saaf hota hai.
    if (obs.deviceId.empty())
        return ConflictVerdict::UnknownOwnershipReadOnly;
    const VendorAppInfo* byName = obs.application.empty()
                                      ? nullptr
                                      : findVendorAppByName(obs.application);
    const VendorAppInfo* byProcess = obs.processOrService.empty()
                                         ? nullptr
                                         : findVendorAppByProcess(obs.processOrService);
    // Naam aur process alag app ki taraf ishara karein to pehchan
    // mashkook hai: companion ke naam par asal conflict chhup nahi
    // sakta. Sirf tab companion verdict hai jab dono (jo maujood
    // hain) non-RGB app hi batayein.
    const VendorAppInfo* observed = byName ? byName : byProcess;
    bool companion = observed && !observed->controlsRgb &&
                     (!byName || !byName->controlsRgb) &&
                     (!byProcess || !byProcess->controlsRgb);
    if (companion)
        return ConflictVerdict::CompanionAppNotConflict;
    switch (obs.evidence) {
        case OwnershipEvidence::VerifiedFree:
            records_.erase(obs.deviceId);
            return ConflictVerdict::NoConflict;
        case OwnershipEvidence::VendorAppRunningOnly:
            // Sirf chal raha hona saboot nahi; record nahi, read-only nahi.
            return ConflictVerdict::RunningOnlyNotConflict;
        case OwnershipEvidence::VerifiedVendorOwned:
        case OwnershipEvidence::ExclusiveAccessConflict:
        case OwnershipEvidence::UnknownOwnership: {
            DeviceConflictRecord rec;
            const VendorAppInfo* app = !obs.application.empty()
                                           ? findVendorAppByName(obs.application)
                                           : findVendorAppByProcess(obs.processOrService);
            rec.application = app ? app->name
                                  : (obs.application.empty() ? "vendor software"
                                                             : obs.application);
            rec.processOrService = obs.processOrService;
            rec.deviceId = obs.deviceId;
            rec.evidence = obs.evidence;
            rec.readOnly = true;
            if (obs.evidence == OwnershipEvidence::UnknownOwnership) {
                rec.currentOwner = "unknown";
                rec.reason = "ownership safely pata nahi chal saka; ehtiyaatan "
                             "device read-only hai";
                rec.resolution = "Check Again se ownership dobara jaancho, ya "
                                 "device ko read-only rakho";
                rec.safeRecovery = {
                    "Is device par commands band rakho, baaki devices chalte rahen",
                    "Check Again dabao — ownership ka verified saboot mile to hi aage barho",
                    "Saboot na mile to device deselected/read-only hi rakho"};
            } else {
                rec.currentOwner = "vendor";
                rec.reason = obs.evidence == OwnershipEvidence::ExclusiveAccessConflict
                                 ? "backend ne exclusive-access error diya"
                                 : "verified check: device vendor software ke paas hai";
                if (!obs.detail.empty()) rec.reason += " (" + obs.detail + ")";
                rec.resolution = rec.application +
                                 " ke andar se is device ki ownership release karo "
                                 "(khud, wahi app se), ya device ko read-only rakho";
                rec.safeRecovery = {
                    "Is device par commands band, queued writes cancel, ownership release",
                    "Pichli lighting restore ki koshish jahan supported ho; "
                    "verified na ho to success ka dawa nahi",
                    rec.application + " mein ja kar device release karo, phir "
                    "Check Again — ownership khud-ba-khud wapas nahi li jati",
                    "Baaki devices par asar nahi, woh chalte rahen"};
            }
            records_[obs.deviceId] = std::move(rec);
            return obs.evidence == OwnershipEvidence::UnknownOwnership
                       ? ConflictVerdict::UnknownOwnershipReadOnly
                       : ConflictVerdict::ConflictReadOnly;
        }
    }
    return ConflictVerdict::UnknownOwnershipReadOnly;
}

bool ConflictManager::hasConflict(const std::string& deviceId) const {
    return records_.count(deviceId) != 0;
}
bool ConflictManager::isReadOnly(const std::string& deviceId) const {
    auto it = records_.find(deviceId);
    return it != records_.end() && it->second.readOnly;
}
const DeviceConflictRecord* ConflictManager::record(const std::string& deviceId) const {
    auto it = records_.find(deviceId);
    return it == records_.end() ? nullptr : &it->second;
}
std::vector<DeviceConflictRecord> ConflictManager::records() const {
    std::vector<DeviceConflictRecord> out;
    for (const auto& [id, rec] : records_) out.push_back(rec);
    return out;
}
void ConflictManager::clear(const std::string& deviceId) { records_.erase(deviceId); }
void ConflictManager::clearAll() { records_.clear(); }

ConflictInfo ConflictManager::toConflictInfo(const DeviceConflictRecord& rec) {
    ConflictInfo info;
    info.application = rec.application;
    info.processOrService = rec.processOrService;
    info.deviceId = rec.deviceId;
    info.reason = rec.reason;
    info.currentOwner = rec.currentOwner;
    info.resolution = rec.resolution;
    return info;
}

} // namespace urgb
