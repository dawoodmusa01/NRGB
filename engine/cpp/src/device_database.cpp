#include "urgb/device_database.hpp"
#include "urgb/config.hpp"
#include "urgb/json.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_set>

namespace urgb {
static std::string lowerOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char ch) { return (char)std::tolower(ch); });
    return s;
}
// Sakht VID/PID parse: "0xZZ", "123abc", -1, 70000 sab refuse.
// Pehle strtoul/cast chup chaap ghalat pehchan bana dete thay.
static bool parseHex(const Json* v, uint16_t& out) {
    out = 0;
    if (!v) return true;  // field hi nahi: 0 = pehchan nahi
    if (v->type() == Json::Type::Number) {
        double d = v->asNumber();
        if (d != std::floor(d) || d < 0 || d > 0xFFFF) return false;
        out = (uint16_t)d;
        return true;
    }
    if (v->type() != Json::Type::String) return false;
    std::string t = v->asString();
    size_t i = 0;
    if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) i = 2;
    if (i >= t.size() || t.size() - i > 4) return false;
    unsigned value = 0;
    for (; i < t.size(); ++i) {
        char ch = t[i];
        value <<= 4;
        if (ch >= '0' && ch <= '9') value += (unsigned)(ch - '0');
        else if (ch >= 'a' && ch <= 'f') value += (unsigned)(10 + ch - 'a');
        else if (ch >= 'A' && ch <= 'F') value += (unsigned)(10 + ch - 'A');
        else return false;
    }
    out = (uint16_t)value;
    return true;
}

bool isVerifiedSupportedController(uint16_t vid, uint16_t pid) {
    // Asal hardware par verified fehrist. Aaj sirf Dawood ka ASUS TUF
    // B850M-E motherboard lighting controller hai (probe verified 2026-12-12). Naya
    // model yahan tabhi aayega jab us ka asal test ho jaye -- file mein
    // status likh dene se kabhi nahi.
    return vid == 0x0B05 && pid == 0x19AF;
}

bool supportedClaimIsCredible(const DeviceRecord& record, std::string& whyNot) {
    if (!mayReceiveCommands(record.status)) {
        whyNot = "status is not supported";
        return false;
    }
    if (lowerOf(record.category) == "ram" || lowerOf(record.connection) == "smbus") {
        // RAM hamesha out (Dawood ka order): status jo bhi likha ho,
        // RAM/SMBus supported claim kabhi credible nahi.
        whyNot = "RAM/SMBus support claim not accepted (RAM out of scope)";
        return false;
    }
    if (!isVerifiedSupportedController(record.vid, record.pid)) {
        whyNot = "this controller is not verified on real hardware";
        return false;
    }
    if (record.id.empty() || lowerOf(record.category) != "motherboard" ||
        lowerOf(record.connection) != "usb-hid") {
        whyNot = "verified controller record identity/category is not valid";
        return false;
    }
    if (record.driverVersion.empty() ||
        lowerOf(record.driverVersion).find("none") != std::string::npos) {
        whyNot = "support claim not accepted without a driver version";
        return false;
    }
    bool anyEffect = false;
    for (const auto& e : record.effects) if (!e.empty()) anyEffect = true;
    if (!anyEffect) {
        whyNot = "support claim not accepted without verified effects";
        return false;
    }
    if (record.manufacturer.empty() || record.model.empty()) {
        whyNot = "support claim not accepted without manufacturer/model";
        return false;
    }
    whyNot.clear();
    return true;
}

MotherboardCompat assessMotherboard(const DeviceRecord& record) {
    std::string whyNot;
    if (supportedClaimIsCredible(record, whyNot))
        return MotherboardCompat::VerifiedSupported;
    switch (record.status) {
        case CompatibilityStatus::Compatible:
        case CompatibilityStatus::DetectedOnly:
        case CompatibilityStatus::Verified:
        case CompatibilityStatus::FullySupported:
        case CompatibilityStatus::PartiallySupported:
            // Supported claim credible na ho to bhi had yehi hai:
            // pehchan hai, command nahi jayega.
            return MotherboardCompat::DetectedOnlyNoCommands;
        case CompatibilityStatus::Unsupported:
            return MotherboardCompat::UnsupportedNoCommands;
        case CompatibilityStatus::NotVerified:
        case CompatibilityStatus::ConflictDetected:
        case CompatibilityStatus::UnknownHardware:
            return MotherboardCompat::UnknownNoCommands;
    }
    return MotherboardCompat::UnknownNoCommands;
}

const char* toString(MotherboardCompat c) {
    switch (c) {
        case MotherboardCompat::VerifiedSupported:
            return "verified supported - commands allowed after select";
        case MotherboardCompat::DetectedOnlyNoCommands:
            return "detected only - no commands (control not verified)";
        case MotherboardCompat::UnsupportedNoCommands:
            return "unsupported - no commands";
        case MotherboardCompat::UnknownNoCommands:
            return "unknown hardware - no commands";
    }
    return "unknown hardware - no commands";
}

// Ek record ko hadood mein rakho: credible na ho to supported status
// nahi rehta, RAM hamesha DETECTED ONLY. Wajah knownIssues mein saaf.
static void enforceHonestStatus(DeviceRecord& d) {
    d.category = lowerOf(d.category);
    d.connection = lowerOf(d.connection);
    if (d.category == "ram" && d.status != CompatibilityStatus::DetectedOnly) {
        d.status = CompatibilityStatus::DetectedOnly;
        if (!d.knownIssues.empty()) d.knownIssues += "; ";
        d.knownIssues += "RAM status forced DETECTED ONLY (RAM out of scope)";
        return;
    }
    std::string whyNot;
    // FULLY SUPPORTED hardware-verified state hai; aaj koi controller
    // us had tak verified nahi, file ka dawa PARTIALLY par rukta hai.
    if (d.status == CompatibilityStatus::FullySupported &&
        supportedClaimIsCredible(d, whyNot)) {
        d.status = CompatibilityStatus::PartiallySupported;
        if (!d.knownIssues.empty()) d.knownIssues += "; ";
        d.knownIssues += "FULLY SUPPORTED claim capped at PARTIALLY "
                         "SUPPORTED (hardware verification pending)";
        return;
    }
    if (mayReceiveCommands(d.status) && !supportedClaimIsCredible(d, whyNot)) {
        d.status = CompatibilityStatus::DetectedOnly;
        if (!d.knownIssues.empty()) d.knownIssues += "; ";
        d.knownIssues += "supported claim downgraded: " + whyNot;
    }
}

void DeviceDatabase::add(DeviceRecord record) {
    // Runtime par add honay wala record bhi wohi sakhti se guzrega.
    enforceHonestStatus(record);
    devices_.push_back(std::move(record));
}
const DeviceRecord* DeviceDatabase::findByVidPid(uint16_t vid, uint16_t pid) const {
    if (vid == 0 || pid == 0) return nullptr;  // 0 pehchan nahi hai
    for (const auto& d : devices_) if (d.vid == vid && d.pid == pid) return &d;
    return nullptr;
}
const DeviceRecord* DeviceDatabase::findById(const std::string& id) const {
    for (const auto& d : devices_) if (d.id == id) return &d;
    return nullptr;
}
void DeviceDatabase::rebuildIdentificationIndex() {
    identificationIndex_.clear();
    vendorFamilyIndex_.clear();
    vendorFamilyAmbiguous_.clear();
    identificationIndex_.reserve(identification_.size());
    for (size_t i = 0; i < identification_.size(); ++i) {
        const auto& r = identification_[i];
        if (r.device.vid != 0 && r.device.pid != 0)
            identificationIndex_.emplace_back(
                ((uint32_t)r.device.vid << 16) | r.device.pid, i);
        if (!r.vendorFamilyOnly()) continue;
        // Ek VID par kai families ho sakti hain (ASUS motherboard lighting + ROG).
        // Maker ek hi ho to pehchan maker tak pakki hai; maker alag
        // hon to pehchan mashkook, koi dawa nahi.
        auto [it, inserted] = vendorFamilyIndex_.emplace(r.device.vid, i);
        if (!inserted &&
            identification_[it->second].device.manufacturer !=
                r.device.manufacturer)
            vendorFamilyAmbiguous_.insert(r.device.vid);
    }
    std::sort(identificationIndex_.begin(), identificationIndex_.end());
}
const IdentificationRecord* DeviceDatabase::findIdentification(uint16_t vid,
                                                               uint16_t pid) const {
    if (vid == 0 || pid == 0) return nullptr;
    uint32_t key = ((uint32_t)vid << 16) | pid;
    auto it = std::lower_bound(
        identificationIndex_.begin(), identificationIndex_.end(), key,
        [](const std::pair<uint32_t, size_t>& entry, uint32_t value) {
            return entry.first < value;
        });
    return it == identificationIndex_.end() || it->first != key
               ? nullptr
               : &identification_[it->second];
}
const IdentificationRecord* DeviceDatabase::findVendorFamily(uint16_t vid) const {
    if (vid == 0 || vendorFamilyAmbiguous_.count(vid)) return nullptr;
    auto it = vendorFamilyIndex_.find(vid);
    return it == vendorFamilyIndex_.end() ? nullptr
                                         : &identification_[it->second];
}
Identification DeviceDatabase::identify(uint16_t vid, uint16_t pid) const {
    Identification out;
    if (const DeviceRecord* v = findByVidPid(vid, pid)) {
        out.kind = IdentificationKind::VerifiedRecord;
        out.verified = v;
        return out;
    }
    if (const IdentificationRecord* r = findIdentification(vid, pid)) {
        out.kind = IdentificationKind::ExactModel;
        out.identification = r;
        return out;
    }
    if (const IdentificationRecord* r = findVendorFamily(vid)) {
        out.kind = IdentificationKind::VendorFamilyOnly;
        out.identification = r;
        return out;
    }
    return out;  // Unknown: UNKNOWN HARDWARE, command kabhi nahi
}
int DeviceDatabase::supportedRecordCount() const {
    int n = 0;
    for (const auto& d : devices_)
        if (mayReceiveCommands(d.status)) ++n;
    return n;
}
int DeviceDatabase::identificationCountForFamily(const std::string& driverFamily) const {
    int n = 0;
    for (const auto& r : identification_)
        if (r.driverFamily == driverFamily) ++n;
    return n;
}

static bool parseRecord(const Json& item, DeviceRecord& d, std::string& error) {
    if (!item.isObject()) { error = "device record is not an object"; return false; }
    auto str = [&](const char* key, std::string& dst) {
        const Json* v = item.find(key);
        if (!v) return true;
        if (v->type() != Json::Type::String) {
            error = std::string(key) + " is not a string";
            return false;
        }
        dst = v->asString();
        return true;
    };
    if (!str("id", d.id) || !str("manufacturer", d.manufacturer) ||
        !str("model", d.model) || !str("revision", d.revision) ||
        !str("category", d.category) || !str("connection", d.connection) ||
        !str("firmwareLimitations", d.firmwareLimitations) ||
        !str("knownIssues", d.knownIssues) ||
        !str("driverVersion", d.driverVersion))
        return false;
    if (!parseHex(item.find("vid"), d.vid) || !parseHex(item.find("pid"), d.pid)) {
        error = "bad vid/pid for " + d.id;
        return false;
    }
    if (const Json* v = item.find("effects")) {
        if (!v->isArray()) { error = "effects is not an array for " + d.id; return false; }
        for (const auto& e : v->asArray()) {
            if (e.type() != Json::Type::String || e.asString().empty()) {
                error = "bad effect entry for " + d.id; return false;
            }
            d.effects.push_back(e.asString());
        }
    }
    auto getInt = [&](const char* key, int& dst) {
        const Json* v = item.find(key);
        if (!v) return true;
        if (v->type() != Json::Type::Number ||
            v->asNumber() != std::floor(v->asNumber()) ||
            v->asNumber() < -1 || v->asNumber() > 100000) {
            error = std::string(key) + " is not a valid count for " + d.id;
            return false;
        }
        dst = (int)v->asNumber();
        return true;
    };
    if (!getInt("ledCount", d.ledCount) || !getInt("zoneCount", d.zoneCount))
        return false;
    auto getBool = [&](const char* key, bool& dst) {
        const Json* v = item.find(key);
        if (!v) return true;
        if (v->type() != Json::Type::Bool) {
            error = std::string(key) + " is not a bool for " + d.id;
            return false;
        }
        dst = v->asBool();
        return true;
    };
    if (!getBool("brightnessSupport", d.brightnessSupport) ||
        !getBool("speedSupport", d.speedSupport) ||
        !getBool("saveRestoreSupport", d.saveRestoreSupport))
        return false;
    if (const Json* v = item.find("zones")) {
        if (!v->isArray()) { error = "zones is not an array for " + d.id; return false; }
        for (const auto& z : v->asArray()) {
            if (!z.isObject()) { error = "zone is not an object for " + d.id; return false; }
            ZoneRecord zone;
            auto zstr = [&](const char* key, std::string& dst) {
                const Json* zv = z.find(key);
                if (!zv) return true;
                if (zv->type() != Json::Type::String) return false;
                dst = zv->asString();
                return true;
            };
            if (!zstr("id", zone.id) || !zstr("label", zone.label) ||
                !zstr("detectNote", zone.detectNote)) {
                error = "bad zone field for " + d.id; return false;
            }
            if (const Json* zv = z.find("ledCount")) {
                if (zv->type() != Json::Type::Number ||
                    zv->asNumber() != std::floor(zv->asNumber()) ||
                    zv->asNumber() < -1 || zv->asNumber() > 100000) {
                    error = "bad zone ledCount for " + d.id; return false;
                }
                zone.ledCount = (int)zv->asNumber();
            }
            if (zone.id.empty()) { error = "zone without id for " + d.id; return false; }
            for (const auto& prev : d.zones)
                if (prev.id == zone.id) {
                    error = "duplicate zone id '" + zone.id + "' for " + d.id;
                    return false;
                }
            d.zones.push_back(std::move(zone));
        }
    }
    std::string status;
    if (!str("status", status)) return false;
    if (!statusFromString(status, d.status)) {
        error = "unknown status '" + status + "' for " + d.id;
        return false;
    }
    if (d.id.empty()) { error = "device record without id"; return false; }
    return true;
}

bool DeviceDatabase::load(const std::filesystem::path& file, std::string& error) {
    std::string text;
    if (!readFile(file, text)) { error = "database file not found"; return false; }
    Json json;
    if (!Json::parse(text, json, error)) return false;
    const Json* list = json.find("devices");
    if (!list || !list->isArray()) { error = "database has no devices array"; return false; }
    std::vector<DeviceRecord> loaded;
    loaded.reserve(list->asArray().size());
    // Duplicate jaanch hash set se: pehle har record pichle tamam
    // records se milta tha (494 records = ~122k muqable har load par).
    std::unordered_set<std::string> seenIds;
    std::unordered_set<uint32_t> seenVidPids;
    for (const auto& item : list->asArray()) {
        DeviceRecord d;
        if (!parseRecord(item, d, error)) return false;
        if (!seenIds.insert(d.id).second) {
            error = "duplicate device record id '" + d.id + "'";
            return false;
        }
        // Ek hi VID/PID par do records hon to pehchan mashkook
        // hai (status jo bhi ho); load rok do, andaza mat lagao.
        if (d.vid != 0 && d.pid != 0 &&
            !seenVidPids.insert(((uint32_t)d.vid << 16) | d.pid).second) {
            error = "duplicate VID/PID for '" + d.id + "'";
            return false;
        }
        enforceHonestStatus(d);
        loaded.push_back(std::move(d));
    }

    // Tier 2: identification records. Ye kabhi supported nahi ho
    // sakte; file mein dawa ho to load par downgrade, wajah saaf.
    std::vector<IdentificationRecord> ident;
    if (const Json* ilist = json.find("identificationRecords")) {
        if (!ilist->isArray()) {
            error = "identificationRecords is not an array";
            return false;
        }
        ident.reserve(ilist->asArray().size());
        std::unordered_set<std::string> identIds;
        std::unordered_set<uint32_t> identVidPids;
        identIds.reserve(ilist->asArray().size() * 2);
        identVidPids.reserve(ilist->asArray().size() * 2);
        for (const auto& item : ilist->asArray()) {
            IdentificationRecord r;
            if (!parseRecord(item, r.device, error)) return false;
            if (auto* v = item.find("ecosystem")) r.ecosystem = v->asString();
            if (auto* v = item.find("driverFamily")) r.driverFamily = v->asString();
            if (seenIds.count(r.device.id)) {
                error = "duplicate device record id '" + r.device.id + "'";
                return false;
            }
            if (!identIds.insert(r.device.id).second) {
                error = "duplicate identification record id '" + r.device.id + "'";
                return false;
            }
            // Ek exact VID/PID par do model ke daway: pehchan
            // mashkook, load rok do.
            if (r.device.vid != 0 && r.device.pid != 0 &&
                !identVidPids
                     .insert(((uint32_t)r.device.vid << 16) | r.device.pid)
                     .second) {
                error = "duplicate identification VID/PID for '" + r.device.id + "'";
                return false;
            }
            if (mayReceiveCommands(r.device.status) ||
                r.device.status == CompatibilityStatus::ConflictDetected ||
                r.device.status == CompatibilityStatus::UnknownHardware) {
                // Identification tier ki had: DETECTED ONLY ya UNSUPPORTED.
                if (r.device.status != CompatibilityStatus::Unsupported) {
                    r.device.status = CompatibilityStatus::DetectedOnly;
                    if (!r.device.knownIssues.empty()) r.device.knownIssues += "; ";
                    r.device.knownIssues +=
                        "identification record status forced DETECTED ONLY "
                        "(identification is not support)";
                }
            }
            enforceHonestStatus(r.device);  // RAM wali sakhti bhi
            r.device.present = false;
            ident.push_back(std::move(r));
        }
    }
    devices_ = std::move(loaded);
    identification_ = std::move(ident);
    rebuildIdentificationIndex();
    return true;
}

bool loadResearchCatalog(const std::filesystem::path& file,
                         std::vector<ResearchEntry>& entries, std::string& error) {
    std::string text;
    if (!readFile(file, text)) { error = "research catalog file not found"; return false; }
    Json json;
    if (!Json::parse(text, json, error)) return false;
    const Json* list = json.find("entries");
    if (!list || !list->isArray()) { error = "catalog has no entries array"; return false; }
    std::vector<ResearchEntry> loaded;
    loaded.reserve(list->asArray().size());
    for (const auto& item : list->asArray()) {
        ResearchEntry e;
        auto str = [&](const char* key) {
            const Json* v = item.find(key);
            return v ? v->asString() : std::string{};
        };
        e.manufacturer = str("manufacturer");
        e.ecosystem = str("ecosystem");
        e.connection = str("connection");
        e.researchNote = str("researchNote");
        if (auto* v = item.find("categories")) {
            if (!v->isArray()) { error = "categories is not an array"; return false; }
            for (const auto& c : v->asArray()) {
                if (c.type() != Json::Type::String || c.asString().empty()) {
                    error = "bad category entry"; return false;
                }
                e.categories.push_back(lowerOf(c.asString()));
            }
        }
        if (e.manufacturer.empty() || e.categories.empty()) {
            error = "catalog entry without manufacturer/categories";
            return false;
        }
        std::string status = str("status");
        CompatibilityStatus parsed;
        if (!statusFromString(status, parsed)) {
            error = "unknown catalog status '" + status + "' for " + e.manufacturer;
            return false;
        }
        // Catalog kabhi supported dawa nahi kar sakta.
        e.status = CompatibilityStatus::UnknownHardware;
        if (parsed != CompatibilityStatus::UnknownHardware) {
            if (!e.researchNote.empty()) e.researchNote += " ";
            e.researchNote += "[catalog status claim '" + status +
                              "' downgraded to UNKNOWN HARDWARE at load]";
        }
        loaded.push_back(std::move(e));
    }
    entries = std::move(loaded);
    return true;
}
} // namespace urgb
