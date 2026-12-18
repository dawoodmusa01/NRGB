#pragma once
#include "urgb/peripheral_drivers.hpp"
#include "urgb/types.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace urgb::neuro {

// =====================================================================
// Neuro Engine SDK — N/RGB ka apna SDK (2026-12-13, owner order).
//
// Dawood ka hukm saaf hai: LampArray jugaad hai, apna driver chahiye
// har brand ka, jaise ASUS motherboard ka apna driver banaya tha.
// Ye SDK wahi apna raasta hai:
//
//   1. Apni API — zones, capabilities, frame renderer, colour order.
//      Koi vendor SDK, koi Windows sahulat is layer ke andar nahi.
//   2. Har brand ka apna driver module — mechanism study ke baad
//      likha gaya descriptor: transport, control path, risk, aur
//      agla qadam. Module ka hona control ka dawa nahi hai.
//   3. Reverse-engineering workbench — apne device se liye gaye
//      captures ka tajziya: kaun si byte constant hai, kaun si rang
//      hai, kaun si checksum/counter hai. Yehi woh auzaar hai jis se
//      ASUS driver bana tha, ab har brand ke liye aam hai.
//   4. Promotion gate — driver tab hi controllable hota hai jab
//      saboot poora ho: exact pehchan, capture set, template
//      validation, mock test, malik ke saamne physical test, aur
//      restore verified. Ek bhi kam ho to gate band, wajah saaf.
//
// Clean-room usool: kisi software (Peripheral Lighting Service, vendor peripheral lighting service, motherboard onboard lighting,
// External Lighting Controller, External Lighting Controller) ka code, protocol bytes ya packet layout copy
// nahi. Mechanism samjha gaya hai, code apna hai. Jo khatarnak hai
// (SMBus/SPD, EEPROM streaming, andaza HID packet) woh gate se
// bahar hai aur wajah har descriptor mein likhi hai.
// =====================================================================

// --- Apni API: rang, zone, capability --------------------------------

enum class ColourOrder { Rgb, Grb, Bgr, Rbg, Gbr, Brg };
const char* toString(ColourOrder order);

// Brightness 0..100 rang par scale; 100 = rang jaisa hai waisa.
RgbColor scaleBrightness(RgbColor colour, int brightness);
// Frame ko device ki colour order mein bytes banana (per LED 3 bytes).
std::vector<uint8_t> packFrame(const std::vector<RgbColor>& frame,
                               ColourOrder order);

struct NeuroZone {
    std::string id;
    std::string label;
    int ledCount = -1;  // -1 = maloom nahi, andaza kabhi nahi
};

// Frame renderer: har driver ke liye ek hi apna effect engine.
// phase 0..1 animation ka waqt hai; ledCount <= 0 par khaali frame.
// Effects: off, static, breathing, rainbow, wave, comet, gradient,
// colour-cycle. Na-maloom effect par khaali frame (fake nahi).
std::vector<RgbColor> renderFrame(const std::string& effect, int ledCount,
                                  RgbColor colour,
                                  const std::vector<RgbColor>& stops,
                                  double phase, int brightness);

// --- Har brand ka apna driver module ---------------------------------

// Driver kis haal mein hai — yehi sach UI aur report mein jata hai.
enum class OwnDriverState {
    VerifiedOwn,        // apna driver, malik ke saamne verified (ASUS)
    OfficialSdkClient,  // apna client, vendor ki documented SDK par
    CaptureReady,       // apna module + workbench tayyar, device capture baaki
    DetectionOnly,      // pehchan hai, control ka mehfooz raasta nahi
    BlockedDangerous,   // raasta hai lekin khatarnak, band hai wajah ke saath
    UnsupportedScope,   // lighting scope hi nahi (Stream Deck waghera)
};
const char* toString(OwnDriverState state);

enum class RiskClass {
    Low,          // documented/verified, volatile write
    Medium,       // profile/EEPROM save mumkin, ehtiyaat lazmi
    High,         // pump/fan/profile saath bandha hai
    Critical,     // SPD/bus/boot khatra (SMBus RAM)
};
const char* toString(RiskClass risk);

struct NeuroDriverModule {
    std::string familyId;
    std::string displayName;
    std::string manufacturer;
    std::vector<std::string> categories;
    std::string transport;       // "usb-hid", "smbus", "i2c", "header"
    OwnDriverState state = OwnDriverState::DetectionOnly;
    RiskClass risk = RiskClass::Medium;
    bool vendorAppRequired = false;
    bool controllableToday = false;  // sirf VerifiedOwn par true
    std::string mechanism;  // mechanism study ka khulasa, apne alfaaz
    std::string nextStep;   // promotion ke liye agla asal qadam
    std::string danger;     // khatra ho to wajah, warna khaali
};

// Saare brand modules: catalog families + RAM/GPU/Colorful waghera jo
// catalog mein nahi thay. Har module apna hai; controllableToday
// sirf ASUS verified controller par true hai.
const std::vector<NeuroDriverModule>& neuroDriverModules();
const NeuroDriverModule* findNeuroModule(const std::string& familyId);

struct NeuroSdkSummary {
    int total = 0;
    int verifiedOwn = 0;
    int officialSdkClient = 0;
    int captureReady = 0;
    int detectionOnly = 0;
    int blockedDangerous = 0;
    int unsupportedScope = 0;
    int controllableToday = 0;
};
NeuroSdkSummary neuroSdkSummary();

// --- Reverse-engineering workbench ------------------------------------
// Apne device, malik ke saamne, vendor app se ek variable ek waqt
// mein badal kar capture liya jata hai. Workbench un captures ko
// parh kar batata hai ke har byte ka kirdar kya hai. Ye kisi aur
// project ka data nahi leta; saboot sirf apna capture hai.

struct CaptureSample {
    std::string label;        // "static red", "static green", "off"
    bool hasColour = false;   // requested colour maloom hai?
    RgbColor requested{};     // jo rang maanga gaya tha
    std::vector<uint8_t> bytes;
};

enum class ByteRole {
    Constant,        // har capture mein ek jaisi (header/opcode/zone)
    ColourRed,
    ColourGreen,
    ColourBlue,
    ColourRedInverted,
    ColourGreenInverted,
    ColourBlueInverted,
    ChecksumSum,     // pehli bytes ka sum mod 256
    ChecksumXor,     // pehli bytes ka xor
    Counter,         // har capture mein +1 (sequence)
    UnknownChanging, // badalti hai, kirdar pakka nahi
};
const char* toString(ByteRole role);

struct CaptureAnalysis {
    bool ok = false;
    std::string error;
    size_t packetLength = 0;
    std::vector<ByteRole> roles;  // har offset ka kirdar
    int constantBytes = 0;
    int colourBytes = 0;
    int checksumBytes = 0;
    int unknownChangingBytes = 0;
    // Rang ke offsets kis order mein aaye (pehle teen colour offsets).
    std::string colourOrder;  // "RGB", "GRB", ... ya "unknown"
    std::vector<std::string> warnings;
};

// Shartein: kam az kam 3 samples, sab ki lambai ek, kam az kam 2
// alag rang. Na ho to ok=false aur wajah — andaza tajziya nahi.
CaptureAnalysis analyzeCaptures(const std::vector<CaptureSample>& samples);

// Tajziye se packet template: constant bytes base mein, rang wale
// offsets render par bharte hain, checksum dobara banta hai.
// UnknownChanging byte ho to template nahi banta (kirdar pakka
// nahi to packet andaza hoga, aur andaza packet mana hai).
struct PacketTemplate {
    bool valid = false;
    std::string error;
    std::vector<uint8_t> base;
    std::vector<ByteRole> roles;
    std::vector<uint8_t> render(RgbColor colour) const;
};
PacketTemplate buildTemplate(const CaptureAnalysis& analysis,
                             const CaptureSample& reference);

// --- Promotion gate ----------------------------------------------------
// ASUS wala raasta, har brand ke liye lazmi. Sab saboot ho tab hi
// driver controllable; warna missing list saaf batati hai kya baaki hai.
struct PromotionEvidence {
    bool exactIdentity = false;       // VID/PID/interface/model pakka
    bool captureSetComplete = false;  // off + 3 rang + brightness, ek variable
    bool templateValidated = false;   // workbench template, unknown byte nahi
    bool mockTestsPass = false;       // apne tests pass
    bool physicalTestOwnerPresent = false;  // malik ke saamne asal test
    bool restoreVerified = false;     // purani halat wapas aati hai
    bool volatileOnly = false;        // EEPROM/flash streaming nahi
};
struct PromotionDecision {
    bool controllable = false;
    std::vector<std::string> missing;
};
PromotionDecision evaluatePromotion(const PromotionEvidence& evidence);

}  // namespace urgb::neuro
