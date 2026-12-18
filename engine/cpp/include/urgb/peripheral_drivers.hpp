#pragma once
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace urgb {

// ------------------------------------------------------------------
// Verified-ish peripherals from the owner's PC (unchanged behaviour).
// ------------------------------------------------------------------

// Glorious Model O wired (258A:0036), Sinowealth protocol.
// Config READ is verified (520-byte feature report). Writing changes the
// mouse EEPROM/profile, so write support is implemented nowhere in this
// driver yet: apply() refuses until Dawood is present for a careful
// test with a config backup first. Status stays DETECTED ONLY and the
// UI label is "test baaki". DPI/buttons/profile are never touched.
struct MouseConfigInfo {
    int effect = -1;
    int brightnessByte = -1;
    RgbColor color{};
    bool parsed = false;
};
bool parseMouseConfig(const std::vector<uint8_t>& config, MouseConfigInfo& out);

class GloriousMouseDriver : public IDriver {
public:
    static constexpr uint16_t kVid = 0x258A;
    static constexpr uint16_t kPid = 0x0036;
    static constexpr bool kWriteEnabled = false;  // EEPROM ehtiyaat

    explicit GloriousMouseDriver(std::shared_ptr<IHidTransport> transport)
        : transport_(std::move(transport)) {}
    std::string name() const override { return "glorious-model-o"; }
    bool probe(const DeviceRecord& device, std::string& error) override;
    bool apply(const DeviceRecord& device, const EffectSettings& settings,
               std::string& error) override;
    bool restore(const DeviceRecord& device, std::string& error) override;
    bool present();
    bool readConfig(MouseConfigInfo& out, std::string& error);
private:
    std::shared_ptr<IHidTransport> transport_;
};

// Bloody MS68 (1956:BA11): protocol undocumented, status UNSUPPORTED.
// Presence can be detected over USB; no command is ever sent. The
// research path is peripheral-lighting USB capture with Dawood present
// (docs/keyboard-ms68-capture-plan.md). No fake support claim.
class BloodyKeyboardDriver : public IDriver {
public:
    static constexpr uint16_t kVid = 0x1956;
    static constexpr uint16_t kPid = 0xBA11;

    explicit BloodyKeyboardDriver(std::shared_ptr<IHidTransport> transport)
        : transport_(std::move(transport)) {}
    std::string name() const override { return "bloody-ms68"; }
    bool probe(const DeviceRecord& device, std::string& error) override;
    bool apply(const DeviceRecord& device, const EffectSettings& settings,
               std::string& error) override;
    bool restore(const DeviceRecord& device, std::string& error) override;
    bool present();
private:
    std::shared_ptr<IHidTransport> transport_;
};

// ------------------------------------------------------------------
// Protocol-family driver skeletons (2026-12-12 architecture expansion).
//
// Har badi RGB family ke liye ek driver skeleton hai jo IDriver
// interface par hai, taake kal ko ek ek family asal hardware par
// verified ho kar on ho sakay. Aaj har skeleton ki had saaf hai:
//   probe()   sirf exact VID/PID pehchan confirm karta hai;
//   apply()   hamesha saaf error deta hai ke protocol verified nahi;
//   restore() bhi waisa hi error;
//   transport ko kabhi kholta hi nahi, command kabhi nahi bhejta.
// Andaza command kabhi nahi: protocol pakka maloom na ho to driver
// band rehta hai. Code is project ka apna hai; VID/PID public facts
// hain, kisi aur project ka code/protocol copy nahi kiya gaya.
// ------------------------------------------------------------------
// Clean-room architecture note (2026-12-12): bade RGB projects ka
// aam tareeqa -- detector pehchan (VID/PID, kabhi interface/usage
// bhi), phir controller, phir zones/modes -- samajh kar yahan apna
// design likha gaya hai. Kisi project ka code, protocol bytes ya
// packet layout copy nahi kiya gaya; sirf pehchan ke public facts
// (maker/model/VID/PID) liye gaye hain. Har family ki capability
// (zones/modes/direct) tab tak "maloom nahi" hai jab tak asal
// hardware par verified na ho.
enum class FamilyTransportKind {
    UsbHid,
    Smbus,      // RAM/motherboard: is project mein hamesha band
    I2c,        // GPU/motherboard: unverified, band
    Network,    // Hue/Nanoleaf/LIFX/Kasa/E1.31: research scope
    Serial,     // strip controllers: research scope
    HeaderOnly  // 5V/12V header: motherboard hi controller hai
};
const char* toString(FamilyTransportKind t);

struct DriverFamilyDescriptor {
    std::string familyId;       // "msi-board", data file se milta hai
    std::string displayName;    // "Motherboard Lighting Service"
    std::string manufacturer;
    std::string ecosystem;
    std::vector<std::string> categories;
    std::vector<uint16_t> vendorIds;  // maker ki pehchan ke liye
    // Exact model pehchan (public VID/PID). Khali ho to probe kabhi
    // haan nahi kehta: exact model pakka nahi to dawa bhi nahi.
    std::vector<std::pair<uint16_t, uint16_t>> exactIds;
    FamilyTransportKind transport = FamilyTransportKind::UsbHid;
    // Match criteria ki bareeki: -1/0 = maloom nahi, dawa nahi.
    // Kuch devices kai HID interfaces dikhate hain; ghalat interface
    // par command bhejna mana hai, is liye ye fields pehchan ka
    // hissa hain, andaza kabhi nahi bhara jata.
    int interfaceNumber = -1;
    uint16_t usagePage = 0;
    uint16_t usage = 0;
    bool protocolVerified = false;    // aaj sab ke liye false
    bool zonesKnown = false;          // zone layout verified?
    bool modesKnown = false;          // hardware modes verified?
    bool directModeKnown = false;     // per-LED direct verified?
    std::string researchNote;
};
const std::vector<DriverFamilyDescriptor>& driverFamilyCatalog();
const DriverFamilyDescriptor* findDriverFamily(const std::string& familyId);

// Detector registry: enumerated HID device dekh kar kaun si families
// exact pehchan ka dawa karti hain. Ek se zyada dawedar hon to
// pehchan mashkook hai -- unambiguousFamily nullptr deta hai aur
// koi driver claim nahi karta (DriverManager ki wohi sakhti).
class DetectorRegistry {
public:
    explicit DetectorRegistry(
        const std::vector<DriverFamilyDescriptor>& catalog)
        : catalog_(catalog) {}
    std::vector<const DriverFamilyDescriptor*> matchCandidates(
        uint16_t vid, uint16_t pid, uint16_t usagePage = 0,
        uint16_t usage = 0) const;
    const DriverFamilyDescriptor* unambiguousFamily(
        uint16_t vid, uint16_t pid, uint16_t usagePage = 0,
        uint16_t usage = 0) const;
private:
    const std::vector<DriverFamilyDescriptor>& catalog_;
};

class SkeletonDriver : public IDriver {
public:
    SkeletonDriver(DriverFamilyDescriptor descriptor,
                   std::shared_ptr<IHidTransport> transport)
        : descriptor_(std::move(descriptor)), transport_(std::move(transport)) {}
    std::string name() const override { return descriptor_.familyId; }
    const DriverFamilyDescriptor& descriptor() const { return descriptor_; }
    // Pehchan confirm, bas. Supported/RAM record kabhi claim nahi.
    bool probe(const DeviceRecord& device, std::string& error) override;
    // Protocol verified nahi: saaf error, command kabhi nahi.
    bool apply(const DeviceRecord& device, const EffectSettings& settings,
               std::string& error) override;
    bool restore(const DeviceRecord& device, std::string& error) override;
    // Exact pehchan wala hardware laga hai ya nahi (sirf enumerate).
    bool present();
private:
    DriverFamilyDescriptor descriptor_;
    std::shared_ptr<IHidTransport> transport_;
};

// Named family skeletons. Har ek apni family descriptor se banta hai.
// Family id catalogue mein na mile to khaali descriptor (koi claim
// nahi) -- nullptr deref se crash kabhi nahi.
inline DriverFamilyDescriptor skeletonDescriptorOrEmpty(const char* familyId) {
    const DriverFamilyDescriptor* d = findDriverFamily(familyId);
    return d ? *d : DriverFamilyDescriptor{};
}
#define URGB_SKELETON_DRIVER(ClassName, FamilyId)                              \
    class ClassName : public SkeletonDriver {                                  \
    public:                                                                    \
        explicit ClassName(std::shared_ptr<IHidTransport> transport)           \
            : SkeletonDriver(skeletonDescriptorOrEmpty(FamilyId),              \
                             std::move(transport)) {}                          \
    }
URGB_SKELETON_DRIVER(AsusBoardLightingFamilyDriver, "asus-board-lighting-usb");       // 19AF real BoardLightingDriver ka hai, ye usay claim nahi karta
URGB_SKELETON_DRIVER(MsiBoardDriver, "msi-board");
URGB_SKELETON_DRIVER(GigabyteBoardDriver, "gigabyte-board");
URGB_SKELETON_DRIVER(AsrockBoardDriver, "asrock-board");
URGB_SKELETON_DRIVER(RazerPeripheralDriver, "razer-rest");
URGB_SKELETON_DRIVER(CorsairSdkSkeletonDriver, "corsair-sdk");
URGB_SKELETON_DRIVER(LogitechGDriver, "logitech-g");
URGB_SKELETON_DRIVER(SteelSeriesDriver, "steelseries-gg");
URGB_SKELETON_DRIVER(HyperXDriver, "hyperx-lighting");
URGB_SKELETON_DRIVER(HpOmenDriver, "hp-omen");  // DETECTED ONLY, exactIds khaali, apply hamesha refuse
URGB_SKELETON_DRIVER(CoolerMasterDriver, "cooler-master-fan-lighting");
URGB_SKELETON_DRIVER(NzxtCamDriver, "nzxt-cooling");
URGB_SKELETON_DRIVER(LianLiDriver, "lian-li-fan-lighting");
URGB_SKELETON_DRIVER(ThermaltakeDriver, "thermaltake-tt-rgb");
URGB_SKELETON_DRIVER(GloriousFamilyDriver, "glorious-core");
URGB_SKELETON_DRIVER(BloodyFamilyDriver, "bloody-a4tech");
URGB_SKELETON_DRIVER(HyteDriver, "hyte-nexus");
URGB_SKELETON_DRIVER(ElgatoDriver, "elgato-streamdeck");
URGB_SKELETON_DRIVER(HoltekOemDriver, "holtek-oem");
URGB_SKELETON_DRIVER(AsusRogPeripheralDriver, "asus-rog-peripherals");
URGB_SKELETON_DRIVER(AocAgonDriver, "aoc-agon");
URGB_SKELETON_DRIVER(AlienwareDriver, "alienware-dell");
URGB_SKELETON_DRIVER(AnneProDriver, "obinslab-anne");
URGB_SKELETON_DRIVER(ArcticRgbDriver, "arctic-rgb");
URGB_SKELETON_DRIVER(AresonOemDriver, "areson-oem");
URGB_SKELETON_DRIVER(CougarDriver, "cougar");
URGB_SKELETON_DRIVER(CreativeDriver, "creative-soundblaster");
URGB_SKELETON_DRIVER(CryorigDriver, "cryorig");
URGB_SKELETON_DRIVER(DrgbAirgooDriver, "drgb-airgoo");
URGB_SKELETON_DRIVER(InstantMouseOemDriver, "instant-mouse-oem");
URGB_SKELETON_DRIVER(IntelArcDriver, "intel-arc");
URGB_SKELETON_DRIVER(ClevoDriver, "clevo-ionico");
URGB_SKELETON_DRIVER(JginyueDriver, "jginyue");
URGB_SKELETON_DRIVER(KeychronQmkDriver, "keychron-qmk");
URGB_SKELETON_DRIVER(LgMonitorDriver, "lg-monitor");
URGB_SKELETON_DRIVER(LegoDimensionsDriver, "lego-dimensions");
URGB_SKELETON_DRIVER(LenovoLaptopDriver, "lenovo-laptop");
URGB_SKELETON_DRIVER(MntReformDriver, "mnt-reform");
URGB_SKELETON_DRIVER(SinowealthOemDriver, "sinowealth-oem");
URGB_SKELETON_DRIVER(SonyControllerDriver, "sony-controller");
#undef URGB_SKELETON_DRIVER

// Saari families ke skeleton drivers ek saath (registry). UI wiring
// alag kaam hai; ye sirf architecture hai, koi command nahi bhejta.
std::vector<std::shared_ptr<IDriver>> makeSkeletonDrivers(
    std::shared_ptr<IHidTransport> transport);

} // namespace urgb
