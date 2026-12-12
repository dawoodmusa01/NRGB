#pragma once
#include "urgb/types.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace urgb {

// Verified hardware records only. A record's status decides whether the
// device may ever receive commands; unknown hardware never does.
//
// Sakhti (Dawood ki hidayat: har motherboard ke saath compatible honay
// ki taraf kaam ho, lekin jhooti claim kabhi na ho): database file mein
// koi record khud ko FULLY/PARTIALLY SUPPORTED likh de to code andha
// bharosa nahi karta. Supported status tabhi rehta hai jab record ke
// paas asal pehchan (USB VID/PID), driver version aur effects ki fehrist
// ho; warna record load par hi DETECTED ONLY ho jata hai aur command
// kabhi nahi jata. Jo motherboard asal hardware par test nahi hua, woh
// supported nahi likha jayega — unknown par sirf detect/unsupported
// saaf likha aayega.
bool supportedClaimIsCredible(const DeviceRecord& record, std::string& whyNot);

// Ek motherboard record ki asal had: UI yehi sach dikhayegi.
enum class MotherboardCompat {
    VerifiedSupported,      // asal hardware par verified, command ja sakta hai
    DetectedOnlyNoCommands, // pehchan hai, control verified nahi
    UnsupportedNoCommands,  // saaf unsupported
    UnknownNoCommands       // pehchan verified nahi, command kabhi nahi
};
MotherboardCompat assessMotherboard(const DeviceRecord& record);
const char* toString(MotherboardCompat c);

class DeviceDatabase {
public:
    bool load(const std::filesystem::path& file, std::string& error);
    void add(DeviceRecord record);
    const std::vector<DeviceRecord>& devices() const { return devices_; }
    const DeviceRecord* findByVidPid(uint16_t vid, uint16_t pid) const;
    const DeviceRecord* findById(const std::string& id) const;
private:
    std::vector<DeviceRecord> devices_;
};

} // namespace urgb
