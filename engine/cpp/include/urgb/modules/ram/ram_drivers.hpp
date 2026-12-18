#pragma once
// N/RGB apne RAM drivers — staging (2026-12-14).
// Clean-room: mechanism samjha gaya hai, code apna hai. Kisi doosre
// software ka code, register map ya protocol bytes yahan nahi hain.
// Isi liye har module ka write-template khaali hai jab tak apne
// device se capture le kar validate na ho jaye — gate band rehta hai
// aur koi write nahi jati. Ye jhootha "kaam karta hai" nahi hai.
#include <cstdint>
#include <string>
#include <vector>

namespace nrgb::ram {

struct Rgb { uint8_t r = 0, g = 0, b = 0; };
bool operator==(Rgb a, Rgb b);

// Brightness 0..100 scale; 100 = rang jaisa hai waisa. Range se
// bahar value clamp hoti hai, kabhi wrap nahi.
Rgb scaleBrightness(Rgb colour, int brightness);

enum class ColourOrder { Rgb, Grb, Bgr };
std::vector<uint8_t> packFrame(const std::vector<Rgb>& frame, ColourOrder order);

// --- SMBus transport abstraction ------------------------------------
// Asal Windows SMBus access kernel driver maangta hai jo abhi nahi
// hai. Driver logic is interface ke peeche hai; tests mock use
// karte hain, asal transport baad me promotion gate ke baad lagega.
struct ISmbusTransport {
    virtual ~ISmbusTransport() = default;
    virtual bool writeByte(uint8_t address, uint8_t reg, uint8_t value) = 0;
};

// Ek write step jo validated template se aata hai.
struct WriteStep { uint8_t address; uint8_t reg; uint8_t value; };

// Template: apne device ke capture se validate shuda raasta.
// allowlist ke baghair koi step chal hi nahi sakta.
struct WriteTemplate {
    bool validated = false;                 // capture se sabit?
    std::vector<uint8_t> allowedAddresses;  // sirf LED controller
    uint8_t regMin = 0, regMax = 0;         // sirf LED register range
    std::vector<WriteStep> steps;
};

// SPD EEPROM ka ilaqa (DDR modules par aam taur par 0x50..0x57)
// hamesha hard-block hai — template kuch bhi kahe, wahan write
// kabhi nahi jayegi. SPD bigda to RAM boot hi nahi hogi.
// Inline on purpose: the non-experimental own-driver safety gate
// also checks this, so it must link in experimental-OFF builds
// where modules/ram_drivers.cpp is not compiled.
inline bool isSpdAddress(uint8_t address) {
    return address >= 0x50 && address <= 0x57;
}

enum class WriteRefusal {
    None, NoTransport, IdentityNotConfirmed, GateIncomplete,
    TemplateNotValidated, SpdBlocked,
    AddressNotAllowed, RegisterOutOfRange, TransportFailed
};
const char* toString(WriteRefusal r);

// Saare steps pehle validate hote hain; ek bhi galat ho to zero
// writes jati hain (aadha kaam kabhi nahi).
WriteRefusal executeTemplate(ISmbusTransport* transport,
                             const WriteTemplate& tmpl);

// --- Promotion gate (ASUS wala tareeqa) ------------------------------
struct PromotionGate {
    bool exactIdentity = false;
    bool captureSet = false;
    bool templateValidated = false;
    bool mockTestsPass = false;
    bool physicalTestOwnerPresent = false;
    bool restoreVerified = false;
    bool volatileOnly = false;
    bool complete() const;
};

// --- Detection pehchan (SMBIOS se, sirf pehchan — write ki ijazat nahi)
struct ModuleIdentity {
    std::string manufacturer;  // SMBIOS Type 17 se
    std::string partNumber;
    std::string generation;    // "DDR4" / "DDR5" / ""
};

enum class Brand { CorsairDram, CorsairVengeance, GigabyteBoard2Dram,
                   HyperXDram, KingstonFury, Crucial, Unknown };
const char* toString(Brand b);
// Manufacturer/part-number ke alfaaz se brand pehchan. Na mile to
// Unknown — andaza kabhi nahi. G.Skill/ADATA/TeamGroup ke liye is
// staging me module hai hi nahi (source extract me nahi thay).
Brand identifyBrand(const ModuleIdentity& id);

struct RamModule {
    Brand brand;
    std::string familyId;
    std::string displayName;
    std::string generations;   // mechanism study ka khulasa
    std::string mechanism;     // apne alfaaz me
    std::string nextStep;
    int ledCount = -1;         // -1 = maloom nahi, andaza nahi
    bool controllableToday = false;  // gate poora honay tak hamesha false
};
const std::vector<RamModule>& ramModules();
const RamModule* findModule(Brand b);

// --- Driver -----------------------------------------------------------
class RamDriver {
public:
    explicit RamDriver(const RamModule& module) : module_(module) {}

    // Identity confirm: pehchan module ke brand se exact match kare
    // tab hi aage ka raasta khulta hai. Ghalat pehchan = koi write nahi.
    bool confirmIdentity(const ModuleIdentity& id);

    void setGate(const PromotionGate& gate) { gate_ = gate; }
    void setTemplate(const WriteTemplate& tmpl) { template_ = tmpl; }

    // Static rang ka frame banana (apna encoder): brightness scale +
    // colour order pack. Ye sirf bytes banata hai, hardware ko kuch
    // nahi bhejta.
    std::vector<uint8_t> encodeStaticFrame(const std::vector<Rgb>& leds,
                                           int brightness,
                                           ColourOrder order) const;

    // Asal write: identity + gate + validated template + transport,
    // chaaron lazmi. Ek bhi kam ho to refusal, zero writes.
    WriteRefusal applyTemplate(ISmbusTransport* transport) const;

    bool identityConfirmed() const { return identityOk_; }
    const RamModule& module() const { return module_; }

private:
    const RamModule& module_;
    bool identityOk_ = false;
    PromotionGate gate_{};
    WriteTemplate template_{};
};

}  // namespace nrgb::ram
