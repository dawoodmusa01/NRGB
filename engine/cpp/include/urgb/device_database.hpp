#pragma once
#include "urgb/types.hpp"
#include <filesystem>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>

namespace urgb {

// Device knowledge in three honest tiers (2026-12-12 expansion):
//
// 1. Verified records ("devices" in data/device-database.json): hardware
//    from the owner's actual PC. Only a record whose support claim is
//    credible (below) may ever receive commands. Today that is exactly
//    one: the ASUS motherboard lighting controller 0B05:19AF, PARTIALLY SUPPORTED.
// 2. Identification records ("identificationRecords"): public USB
//    VID/PID knowledge that lets the app NAME hardware it sees -- exact
//    models where the pairing is publicly documented, vendor-family
//    records (pid == 0) where only the maker is certain, and RAM family
//    records. Status is only ever DETECTED ONLY or UNSUPPORTED.
//    Identification is not support: these records never receive
//    commands and are only surfaced when the hardware is present.
// 3. Research catalog (data/research-catalog.json): hundreds of
//    manufacturer/ecosystem/category entries, all UNKNOWN HARDWARE.
//    Research scope only; a brand name is not model support.
//
// Sakhti (Dawood ki hidayat: jhooti claim kabhi na ho): database file
// mein koi record khud ko FULLY/PARTIALLY SUPPORTED likh de to code
// andha bharosa nahi karta. Supported status tabhi rehta hai jab record
// asal verified hardware ho (neeche wali fehrist), us ke paas driver
// version aur effects ki fehrist ho; warna record load par hi
// DETECTED ONLY ho jata hai aur command kabhi nahi jata. Naya model
// supported tabhi hoga jab asal hardware par test ho aur yahan code
// mein us ki entry jaan boojh kar add ho -- file edit se kabhi nahi.
bool supportedClaimIsCredible(const DeviceRecord& record, std::string& whyNot);

// Asal hardware par verified supported controllers. Aaj sirf ek hai.
bool isVerifiedSupportedController(uint16_t vid, uint16_t pid);

// Ek motherboard record ki asal had: UI yehi sach dikhayegi.
enum class MotherboardCompat {
    VerifiedSupported,      // asal hardware par verified, command ja sakta hai
    DetectedOnlyNoCommands, // pehchan hai, control verified nahi
    UnsupportedNoCommands,  // saaf unsupported
    UnknownNoCommands       // pehchan verified nahi, command kabhi nahi
};
MotherboardCompat assessMotherboard(const DeviceRecord& record);
const char* toString(MotherboardCompat c);

// Tier 2 record: pehchan hai, control ka dawa bilkul nahi.
struct IdentificationRecord {
    DeviceRecord device;        // status: DETECTED ONLY ya UNSUPPORTED
    std::string ecosystem;      // "Motherboard Lighting Service", "vendor peripheral lighting", ...
    std::string driverFamily;   // skeleton driver family id, e.g. "msi-board"
    bool vendorFamilyOnly() const { return device.pid == 0 && device.vid != 0; }
    bool isRam() const { return device.category == "ram"; }
};

// VID/PID dekh kar pehchan kitni pakki hai.
enum class IdentificationKind {
    VerifiedRecord,     // tier 1 record mila
    ExactModel,         // tier 2 exact VID/PID: model ka naam pakka, control nahi
    VendorFamilyOnly,   // sirf maker pakka, model/protocol nahi
    Unknown             // kuch pakka nahi: UNKNOWN HARDWARE
};
struct Identification {
    IdentificationKind kind = IdentificationKind::Unknown;
    const DeviceRecord* verified = nullptr;               // VerifiedRecord par
    const IdentificationRecord* identification = nullptr; // ExactModel/VendorFamilyOnly par
    // Command ki ijazat sirf verified supported record ko hai.
    bool mayReceiveCommands() const {
        return kind == IdentificationKind::VerifiedRecord && verified &&
               urgb::mayReceiveCommands(verified->status);
    }
};

// Tier 3: research catalog entry. Status hamesha UNKNOWN HARDWARE.
struct ResearchEntry {
    std::string manufacturer;
    std::string ecosystem;
    std::vector<std::string> categories;
    std::string connection;
    CompatibilityStatus status = CompatibilityStatus::UnknownHardware;
    std::string researchNote;
};
// Catalog load: koi entry supported dawa kare to woh dawa load par hi
// UNKNOWN HARDWARE ho jata hai (note mein wajah likh jati hai).
bool loadResearchCatalog(const std::filesystem::path& file,
                         std::vector<ResearchEntry>& entries, std::string& error);

// Lazy research catalogue: constructing this reads nothing. The
// 387-entry catalogue is parsed on first entries() call (when a
// Compatibility/Research view actually asks), never at startup.
// A failed load is remembered and reported, not retried silently
// on every access; reset() allows an explicit retry.
class LazyResearchCatalog {
public:
    explicit LazyResearchCatalog(std::filesystem::path file)
        : file_(std::move(file)) {}
    bool loaded() const { return state_ == State::Loaded; }
    bool failed() const { return state_ == State::Failed; }
    const std::string& error() const { return error_; }
    const std::vector<ResearchEntry>& entries() {
        if (state_ == State::NotLoaded) {
            state_ = loadResearchCatalog(file_, entries_, error_)
                         ? State::Loaded
                         : State::Failed;
            if (state_ == State::Failed) entries_.clear();
        }
        return entries_;
    }
    void reset() {
        state_ = State::NotLoaded;
        entries_.clear();
        error_.clear();
    }

private:
    enum class State { NotLoaded, Loaded, Failed };
    std::filesystem::path file_;
    State state_ = State::NotLoaded;
    std::vector<ResearchEntry> entries_;
    std::string error_;
};

class DeviceDatabase {
public:
    bool load(const std::filesystem::path& file, std::string& error);
    void add(DeviceRecord record);
    const std::vector<DeviceRecord>& devices() const { return devices_; }
    const std::vector<IdentificationRecord>& identificationRecords() const {
        return identification_;
    }
    const DeviceRecord* findByVidPid(uint16_t vid, uint16_t pid) const;
    const DeviceRecord* findById(const std::string& id) const;
    // Tier 2 exact model (pid != 0), warna nullptr.
    const IdentificationRecord* findIdentification(uint16_t vid, uint16_t pid) const;
    // Tier 2 vendor-family (pid == 0 wala record usi VID ka), warna nullptr.
    const IdentificationRecord* findVendorFamily(uint16_t vid) const;
    // Teeno tiers mein sab se pakki pehchan.
    Identification identify(uint16_t vid, uint16_t pid) const;
    // Ginati sachai ke liye: supported dawa sirf verified par.
    int supportedRecordCount() const;
    int identificationCountForFamily(const std::string& driverFamily) const;
private:
    void rebuildIdentificationIndex();
    std::vector<DeviceRecord> devices_;
    std::vector<IdentificationRecord> identification_;
    // Sorted (VID/PID, index) jode: 494 records par har identify()
    // linear scan karta tha; binary search se woh ~9 muqable hai
    // aur hash table ke muqable RAM bhi kam hai.
    // Vendor-family: VID -> index, aur woh VID jahan maker
    // mashkook hai (do alag makers) wahan koi dawa nahi.
    std::vector<std::pair<uint32_t, size_t>> identificationIndex_;
    std::unordered_map<uint16_t, size_t> vendorFamilyIndex_;
    std::unordered_set<uint16_t> vendorFamilyAmbiguous_;
};

} // namespace urgb
