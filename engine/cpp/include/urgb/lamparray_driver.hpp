#pragma once
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include "urgb/types.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace urgb {

// ------------------------------------------------------------------
// HID LampArray driver (2026-12-13) -- Peripheral Lighting Service / vendor peripheral lighting service ke baghair
// mehfooz raasta.
//
// LampArray USB HID Usage Tables ki documented Lighting and
// Illumination page (0x59) hai; Windows isi ko Dynamic Lighting
// kehta hai. Razer ke kai keyboard/mouse, HP/HyperX aur doosre
// vendor devices ye collection firmware mein dete hain. Jahan
// device khud ye collection de, wahan vendor app (peripheral lighting service) ki zaroorat nahi: host seedha documented feature
// reports bhejta hai.
//
// Clean-room usool: sirf published standard. Report IDs, field
// offsets aur sizes device ke apne descriptor se aate hain
// (HidP value caps); koi byte andaze se nahi banta, kisi aur
// project ka protocol/code copy nahi. Collection na mile, koi
// lazmi field ghayab ho, ya lamp attributes samajh na aayen to
// driver saaf refuse karta hai -- kuch send nahi hota.
//
// Status COMPATIBLE hai jab tak asal device par owner ke saamne
// physical test na ho; VERIFIED sirf ASUS 0B05:19AF hai.
// Corsair RAM is raaste se nahi chalti: woh SMBus par hai, HID
// LampArray collection deti hi nahi (dekho
// docs/LAMPARRAY-DIRECT-v1.00.md).
// ------------------------------------------------------------------

namespace lamparray {
inline constexpr uint16_t kUsagePage = 0x59;
inline constexpr uint16_t kUsageLampArray = 0x01;
inline constexpr uint16_t kUsageLampCount = 0x03;
inline constexpr uint16_t kUsageLampArrayKind = 0x07;
inline constexpr uint16_t kUsageMinUpdateInterval = 0x08;
inline constexpr uint16_t kUsageLampId = 0x21;
inline constexpr uint16_t kUsageRedLevelCount = 0x28;
inline constexpr uint16_t kUsageGreenLevelCount = 0x29;
inline constexpr uint16_t kUsageBlueLevelCount = 0x2A;
inline constexpr uint16_t kUsageIntensityLevelCount = 0x2B;
inline constexpr uint16_t kUsageIsProgrammable = 0x2C;
inline constexpr uint16_t kUsageRedChannel = 0x51;
inline constexpr uint16_t kUsageGreenChannel = 0x52;
inline constexpr uint16_t kUsageBlueChannel = 0x53;
inline constexpr uint16_t kUsageIntensityChannel = 0x54;
inline constexpr uint16_t kUsageUpdateFlags = 0x55;
inline constexpr uint16_t kUsageLampIdStart = 0x61;
inline constexpr uint16_t kUsageLampIdEnd = 0x62;
inline constexpr uint16_t kUsageAutonomousMode = 0x71;
inline constexpr uint32_t kFlagUpdateComplete = 0x01;
// LampArrayKind values (documented enumeration, USB HID Lighting
// and Illumination page / Windows LampArrayKind). List aage barh
// sakti hai: unknown kind par andaza nahi, category khaali.
inline constexpr uint32_t kKindUndefined = 0;
inline constexpr uint32_t kKindKeyboard = 1;
inline constexpr uint32_t kKindMouse = 2;
inline constexpr uint32_t kKindGameController = 3;
inline constexpr uint32_t kKindPeripheral = 4;
inline constexpr uint32_t kKindScene = 5;
inline constexpr uint32_t kKindNotification = 6;
inline constexpr uint32_t kKindChassis = 7;
inline constexpr uint32_t kKindWearable = 8;
inline constexpr uint32_t kKindFurniture = 9;
inline constexpr uint32_t kKindArt = 10;
inline constexpr uint32_t kKindHeadset = 11;
inline constexpr uint32_t kKindMicrophone = 12;
inline constexpr uint32_t kKindSpeaker = 13;
// Is se zyada lamps wali device par har-lamp interrogation mehngi
// aur ghair-mamooli hai; aisi device par refuse, andaza nahi.
inline constexpr uint32_t kMaxLamps = 1024;
}  // namespace lamparray

// 0..255 channel ko lamp ke level count par scale karo. Level
// count 0 = channel supported hi nahi, hamesha 0. Natija kabhi
// levelCount se zyada nahi (device poora report ignore kar deta
// hai agar koi channel apne level count se barh jaye).
uint32_t lampArrayScaleChannel(uint32_t value255, uint32_t levelCount);
uint32_t lampArrayScaleBrightness(int brightnessPercent,
                                  uint32_t intensityLevelCount);

// Descriptor fields mein se exact usage + report ka field. Report
// ID 0 ka matlab hai kisi bhi report mein pehla match.
const HidField* lampArrayFindField(const std::vector<HidField>& fields,
                                   uint16_t usage, int reportId = -1);

// LampArrayKind ko hub category mein badlo: keyboard / mouse /
// headset / mousepad. Peripheral kind (mousepad, speaker, mic,
// webcam) hub ki mousepad jagah par aata hai aur device ka naam
// asal kind saaf batata hai. Baqi kinds (chassis, scene, game
// controller waghera) driver chala sakta hai lekin hub category
// abhi nahi hai, is liye khaali string -- jhooti category nahi.
const char* lampArrayKindCategory(uint32_t kind);
const char* lampArrayKindName(uint32_t kind);

struct LampArrayInfo {
    uint32_t lampCount = 0;
    uint32_t kind = 0;
    uint32_t minUpdateIntervalUs = 0;
    // Sab lamps mein sab se kam level counts: range update ek hi
    // RGBI sab par lagata hai, is liye mehfooz had yehi hai.
    uint32_t redLevels = 0;
    uint32_t greenLevels = 0;
    uint32_t blueLevels = 0;
    uint32_t intensityLevels = 0;
    bool anyProgrammable = false;
    bool hasAutonomousMode = false;
};

class LampArrayDriver : public IDriver {
public:
    static CompatibilityStatus status() {
        return CompatibilityStatus::Compatible;
    }
    explicit LampArrayDriver(std::shared_ptr<IHidTransport> transport)
        : transport_(std::move(transport)) {}

    std::string name() const override { return "hid-lamparray"; }
    // Pehchan: present device jis ke VID/PID par LampArray
    // collection (usage page 0x59, usage 0x01) asal mein mili.
    bool probe(const DeviceRecord& device, std::string& error) override;
    // Sirf static/off, poori device ek range update se. Pehle
    // attributes + har lamp ke level counts parhe jate hain,
    // phir AutonomousMode band (agar device deta hai), phir
    // update. Koi qadam fail ho to autonomous wapas on karne ki
    // koshish aur saaf error -- fake success kabhi nahi.
    bool apply(const DeviceRecord& device, const EffectSettings& settings,
               std::string& error) override;
    // Control device ko wapas: AutonomousMode on. Field hi na ho
    // to saaf error (device khud control rakhta hi nahi tha).
    bool restore(const DeviceRecord& device, std::string& error) override;

    // Sirf pehchan, koi command nahi: backend status/hub ke liye.
    bool hasCollection(uint16_t vid, uint16_t pid);
    // Sirf attributes report parho (lamp count + kind), koi
    // lighting command nahi. Isi se kisi bhi brand ka LampArray
    // device -- database mein ho ya na ho -- hub mein aa sakta
    // hai. Yehi universal raasta hai: pehchan descriptor se,
    // brand list se nahi.
    bool readAttributes(uint16_t vid, uint16_t pid, LampArrayInfo& info,
                        std::string& error);

private:
    struct Opened {
        HidDeviceInfo info;
        std::unique_ptr<IHidSession> session;
        std::vector<HidField> fields;
    };
    bool openCollection(const DeviceRecord& device, Opened& out,
                        std::string& error);
    bool readInfo(Opened& opened, LampArrayInfo& info, std::string& error);
    bool setAutonomous(Opened& opened, bool enabled, std::string& error);
    std::shared_ptr<IHidTransport> transport_;
};

}  // namespace urgb
