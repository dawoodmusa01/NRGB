#include "urgb/conflict.hpp"
#include "urgb/security.hpp"
#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace urgb {
namespace {

std::string normalize(std::string s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    size_t e = s.find_last_not_of(" \t\r\n");
    s = b == std::string::npos ? "" : s.substr(b, e - b + 1);
    // A full path ("C:\\...\\vendor motherboard utility.exe") identifies the same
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
    // Generic lighting-controller categories for ownership conflict checks.
    // N/RGB never names, terminates, disables, or uninstalls other apps.
    static const std::vector<VendorAppInfo> apps = {
        {"External Lighting Controller", "External",
         {"external-rgb-controller", "system-lighting"},
         {"system-lighting-svc"},
         {"motherboard", "gpu", "keyboard", "mouse", "fan"}, true,
         "generic external lighting controller category"},
        {"Motherboard Lighting Service", "Vendor",
         {"motherboard-lighting", "mb-rgb-service", "board-lighting"},
         {"mb-rgb-service"},
         {"motherboard", "gpu"}, true,
         "vendor motherboard lighting service category"},
        {"Peripheral Lighting Service", "Vendor",
         {"peripheral-lighting", "kb-mouse-rgb", "hid-lighting-svc"},
         {"peripheral-rgb-svc"},
         {"keyboard", "mouse", "headset"}, true,
         "vendor peripheral lighting service category"},
        {"Cooling & Fan Lighting Service", "Vendor",
         {"fan-lighting", "cooler-rgb", "cooling-rgb-svc"},
         {"cooling-rgb-svc"},
         {"fan", "controller"}, true,
         "vendor cooling and fan lighting service category"},
        {"Memory Lighting Service", "Vendor",
         {"memory-lighting", "dram-rgb-svc"},
         {"dram-rgb-svc"},
         {"memory"}, true,
         "vendor memory lighting service category"},
        {"System Telemetry Utility", "Companion",
         {"gpu-telemetry", "system-monitor"},
         {}, {"gpu"}, false,
         "hardware monitoring utility; does not control lighting"},
        {"Frame Overlay Utility", "Companion",
         {"frame-overlay", "osd-hooks"},
         {}, {"gpu"}, false,
         "on-screen display utility; does not control lighting"},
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
struct HashEntry { const char* sha256; size_t categoryIndex; };
const HashEntry kProcessHashes[] = {
        {"a4dc5ca0237b8bb6ce6579af7a9522f7613f6798126be65beaa14bfcaa8493f4", 0},
        {"8615d90e2a677ba5f5bb747f8b921d2f47017ad7331bd0c111900a3bdeaa36a6", 0},
        {"35a499b437a3ffb0ed2c6399538b95b899e460cca342ac357459183a204b3f29", 1},
        {"d32d12481e98040677259c96c41d09ecc73c37062a270209715c00505024c74c", 1},
        {"72382730073cf4023d035ae47dacdb6348637a68ae444d3fee96cba1f36b6414", 1},
        {"185d3a6077cd040d0d343029586b115b97b133ac4c6696d6b38900289273b05e", 1},
        {"12f4c384374d8396685d35a827a78525e6bd32d908aa585790cd9ec4d969df15", 1},
        {"8b00d6c9619ebabf82f9ae3abd3dda32643d4f736f2ef0d1fd747c08e6efba8b", 1},
        {"859b8868f7b9e217f0ee4ce6120768d9cdf34967d7bc2489ec19e0de4f983749", 1},
        {"6e03d93b323e4e3dc238e7b1b04654bca090c3c572174a508f36a476012e1d6b", 1},
        {"4957bb5040c548bc1cbcb23d0cbc6fbd843db1a70eef35a8f07b2fcd11438b28", 1},
        {"099a13fe85d31afa1a95125ebaebd1a86177ff41b0a02355d20b36b87968f923", 1},
        {"352c2318dfebf1f8a1e6a7a7b570b2b05a6244ed9905fe4dcaff2f42816cca74", 1},
        {"94f0fa7f897ccce65856dc5a98bae4bf6957a346766613d79414c976d093aa4a", 1},
        {"3e22f8b808b9829450c8ecd56c120e7836eb10dcf734fe388bfa8e515a47e962", 1},
        {"1e438b569f237b4e9d624a675b257d3a71fccdf92df74ba4cadf972eef62b7f6", 1},
        {"fa63687486fdc3fb3075d6ffa684fa9cfd45517401689e7a87b28312f1aedb42", 1},
        {"4185df1a0826b087d2dfde71523575bd02c605ce2e58e88720612262c3926494", 1},
        {"8a1ecc33cae31c84b65e97ff63b5f018125988d79d5eba22ba55179414faea02", 1},
        {"471680694395d98125915319edb0c5c8e28f2066695911824ec19252dc155784", 1},
        {"20983dd4656f8496d89a10cfba6c2fbc071e63e7e8ed77532f3795fa037753a9", 1},
        {"32ee4d71aacefbe86dfcbc2c91c9f83a931baa0db493e70d0183c0c7aeb089a7", 1},
        {"bb8d0f2bbb248c46d23359d566c7823c2df09fdd7ed5189a22e85226edd3bd63", 1},
        {"698a2c415fc62f53168d799d5e0cd2816231171b4b8383c5cfc67ba42b181bcd", 1},
        {"d0ce7872bd3b2bee03470626b3333cb2d8f472afa83754d8888e3275d73331ca", 1},
        {"5fe7f8e309ec796584cae97829e4499ec0685d23261451f8990a50eee3f69e8e", 2},
        {"e9471b02f2f03b366dcf3760db81b8dabdce32fecbd0232d74834188f0ec3a6f", 2},
        {"5495031d52d7fc596a206d640faec70075861ebfcd6c9c76cc1b8377a81c188b", 2},
        {"4726ada5ef19384fa5852d7d9372c6d540b7c6d1f13e8930882c0e00d836eff0", 2},
        {"4bbffa3e925fd60c745e8ddd38dec8d22699f1eabe2975509dabb0e4c23fe190", 2},
        {"946d4558f941da821f2227b0f25593846fff0f23b68821c705f8556ee0ade2d0", 2},
        {"ba810a0e79e8e5f91ecc82f7999ee558b49ea1474b035d6c604d127b7d807997", 2},
        {"b7d6795d94f1a25221e30a8248039aaaf2d261295af5e2f3248c33fa795b5b36", 2},
        {"df43fe4d0358a5bde64eb0f26fd20d0c724a5bb6d590551c196d33334fc51b1f", 2},
        {"ad9cb6f5f370fbc08458071e76649285f566bda28ce2479b2d9e05d4fcabf182", 2},
        {"cc0f6a78291610f2de1fdf7c7648852be3305598334c54a66e61ca1b37863b1b", 2},
        {"ac487997901436c29c83cd9722e61c02c132d1e726a3671bb5eb0cf03665d53e", 2},
        {"9d91ab8a4e37a77ac4aa45e6bd6bb3b8623a9868ec37daa0ae3f11b7dae110ec", 2},
        {"cbc5367db3c0dc5482f9677369db3e6d8d721aa80ed1d2dc2675f1020795ba7c", 2},
        {"c56d78a947751d3177d9f0bf6371a808c4d74bbde90e534c70a38ae808ec74e0", 2},
        {"7f30e26a6062b03fc3636b14bab5dddb90acea8fbf7731bfedf1fecff7297ba9", 2},
        {"782d2f486802127e8deb500dc7f96a99c1112ca229e0d77dadacad7c89eeb007", 2},
        {"720a2dba6ef1f5a839814f446fbb31698a102a507acc6a44d7fdc2bec5ab99e2", 3},
        {"72120743c25cf2636de32e0fe6bcc900d4b5df3fe8eeb2cf492a31aa41111a81", 3},
        {"6abba11935ee6f5c158a7fab8c2a04bb1244fd74023fb755480a166dbf6a3ada", 3},
        {"5a0c0cc674b6c423fd67a6f4fa8f061bbb24e5522077ba6f0be7751c702499ca", 3},
        {"8b1bb8f4311bc2caa537e61608fe8e680349c6f2d1630d4e85cdf6b97beff212", 3},
        {"0eb3f5751ad59f61f5f872d22c7db47f9808c171a97ed2e58cdfaad1df856a5f", 3},
        {"4e7d4ac87a7374c471ced6ad3505c5c91fe502994c2775a52f4b708acc8076ac", 3},
        {"15360a0b799b3b331d4c4d5c3461ded6e0332c3545b6e7eba8d02f7c4ed37b9f", 3},
        {"956ce0469c0a6d567777542b69e9fcdcc3b6535e437c8cd702c6cfdf97267541", 4},
        {"3140b1dc81fd55cc2ac6c0392e7932a470a7a09046762ab017748199cfb2fa11", 4},
        {"f496d75216515186e66eb20a373092468f2115931b7ce486391c29b94117c78a", 5},
        {"2d7b6ec21289bb9785fd91084182be782c55948d50c28a2b303990679daf7f39", 5},
        {"1960a67224ebe260f25a794b3bb51d66e5ef7c0ac8d403f7ebac3261c9e9e2be", 6},
        {"4495c023731d5a2a6e061c6b257cd3a181ef33a67712fef88470f9fd53c62190", 6},
        {"f134ed68349aa131182a0616893c8195e351f758c33ba17eb39536cae1bc8d92", 6},
};

struct VendorIndex {
    struct Entry { const VendorAppInfo* app; bool serviceName; };
    std::unordered_map<std::string, Entry> byProcess;
    std::unordered_map<std::string, Entry> byHash;
    std::unordered_map<std::string, const VendorAppInfo*> byName;
    VendorIndex() {
        const auto& cat = vendorAppCatalogue();
        for (const auto& h : kProcessHashes) {
            if (h.categoryIndex < cat.size())
                byHash.emplace(h.sha256, Entry{&cat[h.categoryIndex], false});
        }
        for (const auto& app : cat) {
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
    const auto& idx = vendorIndex();
    auto it = idx.byProcess.find(want);
    if (it != idx.byProcess.end()) return it->second.app;
    auto hit = idx.byHash.find(sha256Hex(want));
    return hit == idx.byHash.end() ? nullptr : hit->second.app;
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
        // Generic-name lookup first, then the hashed-fingerprint
        // table: a real controller process matches only by hash,
        // and dropping it here (the clean2 wiring bug) left
        // primaryApplication empty so no warning/pause ever fired.
        const auto& idx = vendorIndex();
        auto it = idx.byProcess.find(want);
        const bool genericHit = it != idx.byProcess.end();
        if (!genericHit) it = idx.byHash.find(sha256Hex(want));
        if (!genericHit && it == idx.byHash.end()) continue;
        const VendorAppInfo* app = it->second.app;
        VendorProcessMatch match;
        match.application = app->name;
        // Hash hits never carry the real process name onward:
        // warnings/responses stay generic, naming nobody.
        match.process = genericHit
                            ? name
                            : (app->processes.empty()
                                   ? std::string("external-controller")
                                   : app->processes.front());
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
        // Companion app (telemetry utility/frame-overlay) RGB nahi chalata: us ka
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
    // Companion (non-RGB) app, masalan System Telemetry Utility: ye RGB device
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
