#include "urgb/conflict.hpp"
#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace urgb {
namespace {

std::string normalize(std::string s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    size_t e = s.find_last_not_of(" \t\r\n");
    s = b == std::string::npos ? "" : s.substr(b, e - b + 1);
    // A full path ("C:\\...\\ArmouryCrate.exe") identifies the same
    // process as its basename; diagnostics from other tools often
    // carry paths, and missing the match would hide a conflict.
    size_t slash = s.find_last_of("/\\");
    if (slash != std::string::npos && slash + 1 < s.size() &&
        s[slash + 1] != ' ' && (slash == 0 || s[slash - 1] != ' '))
        s = s.substr(slash + 1);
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
         {"RazerCentralService"}, {"keyboard", "mouse", "headset"}},
        // HP OMEN: public SDK nahi, OMEN Gaming Hub / Light Studio
        // hi lighting chalata hai. Process naam sirf pakka wala
        // ("OMEN Gaming Hub") rakha hai; baaki andaza nahi.
        {"OMEN Gaming Hub", "HP", {"OMEN Gaming Hub"},
         {}, {"keyboard"}, true,
         "proprietary, koi public SDK nahi; identification only"},
        {"OMEN Light Studio", "HP", {"OMEN Light Studio"},
         {}, {"keyboard"}, true,
         "proprietary, koi public SDK nahi; process naam hardware-verified nahi, identification only"},
        {"SteelSeries GG", "SteelSeries", {"SteelSeriesGG", "SteelSeriesEngine"},
         {"SteelSeriesGGUpdateService"}, {"keyboard", "mouse"}},
        {"MasterPlus+", "Cooler Master", {"MasterPlus", "MasterPlusPlus"},
         {}, {"keyboard", "mouse", "fan"}},
        {"NZXT CAM", "NZXT", {"NZXT CAM", "NZXT.CAM"},
         {"NZXT CAM Service"}, {"fan", "motherboard"}},
        {"Windows Dynamic Lighting", "Microsoft", {"DynamicLighting"},
         {}, {"keyboard", "mouse", "motherboard"}},
        // Phase 3: every backend brand has a conflict-catalogue entry
        // so ownership checks can name the vendor app. Identification
        // only: a running app is still not a conflict by itself, and
        // no entry here is ever terminated/disabled/uninstalled.
        // Process names marked unverified are catalogue hints, not
        // hardware-verified facts.
        {"Colorful iGame Center", "Colorful", {"iGameCenter"},
         {}, {"motherboard", "gpu"}, true,
         "identification only; process name not hardware-verified"},
        {"Biostar Vivid LED DJ", "Biostar", {"VividLedDj", "RGBSync"},
         {}, {"motherboard"}, true,
         "identification only; process name not hardware-verified"},
        {"L-Connect", "Lian Li", {"L-Connect", "LConnect"},
         {}, {"fan", "controller"}},
        {"TT RGB Plus", "Thermaltake", {"TTRGBPlus"},
         {}, {"fan", "controller"}},
        {"NGENUITY", "HyperX", {"NGENUITY", "HyperXNGenuity"},
         {}, {"keyboard", "mouse", "headset"}},
        {"Glorious CORE", "Glorious", {"GloriousCore"},
         {}, {"mouse", "keyboard"}},
        {"Bloody KeyDominator", "Bloody", {"KeyDominator", "Bloody7"},
         {}, {"keyboard", "mouse"}},
        {"Alienware Command Center", "Alienware",
         {"AlienwareCommandCenter"}, {}, {"laptop", "keyboard", "mouse"}},
        {"VIA / QMK Configurator", "Keychron", {"VIA", "QMKToolbox"},
         {}, {"keyboard"}, true,
         "keymap tool; lighting ownership still needs evidence"},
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

namespace {
// Catalogue index, ek dafa banta hai: normalized process/service
// naam -> app, aur normalized app naam -> app. Pehle har running
// process ke liye poori catalogue dobara normalize hoti thi
// (300 process x ~50 naam = hazaron string allocations har scan
// par). Pehla match jeet-ta hai, bilkul purani tartib ki tarah:
// apps catalogue order mein, har app ke processes phir services.
struct VendorIndex {
    struct Entry { const VendorAppInfo* app; bool serviceName; };
    std::unordered_map<std::string, Entry> byProcess;
    std::unordered_map<std::string, const VendorAppInfo*> byName;
    VendorIndex() {
        for (const auto& app : vendorAppCatalogue()) {
            byName.emplace(normalize(app.name), &app);
            for (const auto& proc : app.processes)
                byProcess.emplace(normalize(proc), Entry{&app, false});
            for (const auto& svc : app.services) {
                auto [it, inserted] =
                    byProcess.emplace(normalize(svc), Entry{&app, true});
                // Wahi naam usi app ka process bhi ho to service
                // wala sach barqarar (purana code app ki service
                // list alag se jaanchta tha).
                if (!inserted && it->second.app == &app)
                    it->second.serviceName = true;
            }
        }
    }
};
const VendorIndex& vendorIndex() {
    static const VendorIndex index;
    return index;
}
} // namespace

const VendorAppInfo* findVendorAppByProcess(const std::string& processOrService) {
    std::string want = normalize(processOrService);
    if (want.empty()) return nullptr;
    auto it = vendorIndex().byProcess.find(want);
    return it == vendorIndex().byProcess.end() ? nullptr : it->second.app;
}
bool isVendorProcessName(const std::string& processOrService) {
    return findVendorAppByProcess(processOrService) != nullptr;
}
const VendorAppInfo* findVendorAppByName(const std::string& name) {
    std::string want = normalize(name);
    if (want.empty()) return nullptr;
    auto it = vendorIndex().byName.find(want);
    return it == vendorIndex().byName.end() ? nullptr : it->second;
}

OwnershipEvidence evidenceFromFacts(const OwnershipProbeFacts& facts) {
    // Exclusive-access / verified vendor-owned khud pakka saboot hai,
    // adhoore probe par bhi conflict hi rahega.
    if (facts.exclusiveAccessError)
        return OwnershipEvidence::ExclusiveAccessConflict;
    if (facts.backendReportsVendorOwned)
        return OwnershipEvidence::VerifiedVendorOwned;
    // Probe adhoora/fail: kuch bhi pakka nahi, UnknownOwnership.
    // Verified-free ka dawa kabhi nahi, write kabhi nahi.
    if (!facts.probeComplete)
        return OwnershipEvidence::UnknownOwnership;
    if (facts.backendReportsFree)
        return OwnershipEvidence::VerifiedFree;
    if (!facts.vendorAppRunning && !facts.vendorServiceRunning &&
        facts.identityProbeResponded)
        return OwnershipEvidence::VerifiedFree;
    if (facts.vendorAppRunning || facts.vendorServiceRunning)
        return OwnershipEvidence::VendorAppRunningOnly;
    return OwnershipEvidence::UnknownOwnership;
}

std::vector<VendorProcessMatch> matchVendorProcesses(
    const std::vector<std::string>& processNames) {
    std::vector<VendorProcessMatch> out;
    std::vector<std::string> seen;
    for (const auto& name : processNames) {
        std::string want = normalize(name);
        if (want.empty()) continue;
        // Same process listed repeatedly (multi-instance apps,
        // merged scans) is one match, not N diagnostics rows.
        if (std::find(seen.begin(), seen.end(), want) != seen.end())
            continue;
        seen.push_back(want);
        auto it = vendorIndex().byProcess.find(want);
        if (it == vendorIndex().byProcess.end()) continue;
        const VendorAppInfo* app = it->second.app;
        VendorProcessMatch match;
        match.application = app->name;
        match.process = name;
        match.controlsRgb = app->controlsRgb;
        match.serviceName = it->second.serviceName;
        out.push_back(std::move(match));
    }
    return out;
}

bool isExclusiveAccessErrorText(const std::string& errorText) {
    // Backend error ki shakal: "CreateFile(HID) failed, Win32 error N".
    // Sirf HID open ka error exclusive saboot ban sakta hai; kisi aur
    // operation ka access-denied ownership ka saboot nahi.
    std::string e = errorText;
    std::transform(e.begin(), e.end(), e.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    if (e.find("createfile(hid)") == std::string::npos) return false;
    size_t pos = e.find("win32 error");
    if (pos == std::string::npos) return false;
    long code = -1;
    int digits = 0;
    for (size_t i = pos + 11; i < e.size(); ++i) {
        if (std::isdigit((unsigned char)e[i])) {
            if (code < 0) code = 0;
            // Win32 codes are short; a huge digit run is not a
            // code and must not overflow the accumulator.
            if (++digits > 6) return false;
            code = code * 10 + (e[i] - '0');
        } else if (code >= 0) break;
    }
    // 32 = ERROR_SHARING_VIOLATION, 5 = ERROR_ACCESS_DENIED.
    return code == 32 || code == 5;
}

OwnershipProbeAssessment assessOwnershipProbe(
    const OwnershipProbeInputs& inputs) {
    OwnershipProbeAssessment out;
    out.matches = matchVendorProcesses(inputs.runningProcesses);
    for (const auto& match : out.matches) {
        // Companion app (Afterburner/RTSS) RGB nahi chalata: us ka
        // chalna vendorAppRunning kabhi nahi banata, conflict kabhi
        // nahi.
        if (!match.controlsRgb) continue;
        out.facts.vendorAppRunning = true;
        if (match.serviceName) out.facts.vendorServiceRunning = true;
        if (out.primaryApplication.empty()) {
            out.primaryApplication = match.application;
            out.primaryProcess = match.process;
        }
    }
    out.facts.exclusiveAccessError = inputs.exclusiveAccessError;
    out.facts.identityProbeResponded = inputs.identityProbeResponded;
    // Process scan adhoora ho to "vendor nahi chal raha" kehna jhoot
    // hoga; probe mukammal tab hi jab scan bhi mukammal ho.
    out.facts.probeComplete =
        inputs.probeComplete && inputs.processScanComplete;
    out.evidence = evidenceFromFacts(out.facts);
    return out;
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
