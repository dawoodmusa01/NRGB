#include "urgb/modules/ram/ram_drivers.hpp"
#include <algorithm>
#include <cctype>

namespace nrgb::ram {

bool operator==(Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

Rgb scaleBrightness(Rgb c, int brightness) {
    int pct = std::clamp(brightness, 0, 100);
    auto s = [pct](uint8_t v) {
        return static_cast<uint8_t>((static_cast<int>(v) * pct + 50) / 100);
    };
    return {s(c.r), s(c.g), s(c.b)};
}

std::vector<uint8_t> packFrame(const std::vector<Rgb>& frame, ColourOrder order) {
    std::vector<uint8_t> out;
    out.reserve(frame.size() * 3);
    for (Rgb c : frame) {
        switch (order) {
            case ColourOrder::Rgb: out.insert(out.end(), {c.r, c.g, c.b}); break;
            case ColourOrder::Grb: out.insert(out.end(), {c.g, c.r, c.b}); break;
            case ColourOrder::Bgr: out.insert(out.end(), {c.b, c.g, c.r}); break;
        }
    }
    return out;
}


const char* toString(WriteRefusal r) {
    switch (r) {
        case WriteRefusal::None: return "none";
        case WriteRefusal::NoTransport: return "no-transport";
        case WriteRefusal::IdentityNotConfirmed: return "identity-not-confirmed";
        case WriteRefusal::GateIncomplete: return "gate-incomplete";
        case WriteRefusal::TemplateNotValidated: return "template-not-validated";
        case WriteRefusal::SpdBlocked: return "spd-blocked";
        case WriteRefusal::AddressNotAllowed: return "address-not-allowed";
        case WriteRefusal::RegisterOutOfRange: return "register-out-of-range";
        case WriteRefusal::TransportFailed: return "transport-failed";
    }
    return "unknown";
}

WriteRefusal executeTemplate(ISmbusTransport* transport, const WriteTemplate& t) {
    if (!transport) return WriteRefusal::NoTransport;
    if (!t.validated) return WriteRefusal::TemplateNotValidated;
    // Pehle saari validation, phir writes — aadha kaam kabhi nahi.
    for (const WriteStep& s : t.steps) {
        if (isSpdAddress(s.address)) return WriteRefusal::SpdBlocked;
        if (std::find(t.allowedAddresses.begin(), t.allowedAddresses.end(),
                      s.address) == t.allowedAddresses.end())
            return WriteRefusal::AddressNotAllowed;
        if (s.reg < t.regMin || s.reg > t.regMax)
            return WriteRefusal::RegisterOutOfRange;
    }
    for (const WriteStep& s : t.steps)
        if (!transport->writeByte(s.address, s.reg, s.value))
            return WriteRefusal::TransportFailed;
    return WriteRefusal::None;
}

bool PromotionGate::complete() const {
    return exactIdentity && captureSet && templateValidated && mockTestsPass &&
           physicalTestOwnerPresent && restoreVerified && volatileOnly;
}

static std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char ch) { return std::tolower(ch); });
    return s;
}
static bool contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

Brand identifyBrand(const ModuleIdentity& id) {
    std::string m = lower(id.manufacturer + " " + id.partNumber);
    if (contains(m, "corsair")) {
        // Vengeance purani DDR4 line hai; baaki Corsair DRAM alag module.
        if (contains(m, "vengeance") && id.generation == "DDR4")
            return Brand::CorsairVengeance;
        return Brand::CorsairDram;
    }
    if (contains(m, "kingston") || contains(m, "fury")) return Brand::KingstonFury;
    if (contains(m, "hyperx")) return Brand::HyperXDram;
    if (contains(m, "crucial") || contains(m, "micron")) return Brand::Crucial;
    if (contains(m, "gigabyte") || contains(m, "aorus"))
        return Brand::GigabyteBoard2Dram;
    return Brand::Unknown;  // G.Skill/ADATA/TeamGroup yahan Unknown rahenge
}

const char* toString(Brand b) {
    switch (b) {
        case Brand::CorsairDram: return "corsair-dram";
        case Brand::CorsairVengeance: return "corsair-vengeance";
        case Brand::GigabyteBoard2Dram: return "gigabyte-board2-dram";
        case Brand::HyperXDram: return "hyperx-dram";
        case Brand::KingstonFury: return "kingston-fury";
        case Brand::Crucial: return "crucial";
        case Brand::Unknown: return "unknown";
    }
    return "unknown";
}

const std::vector<RamModule>& ramModules() {
    static const std::vector<RamModule> modules = {
        {Brand::CorsairDram, "corsair-dram", "Corsair DRAM (DDR4/DDR5)",
         "DDR4 + DDR5",
         "Module par LED controller SMBus par baitha hai; rang per-LED "
         "frame ki surat me controller ko jata hai, brightness mode ki "
         "capability hai. SPD usi bus par alag ilaqa hai.",
         "Apne module se capture, template validate, phir gate.", -1, false},
        {Brand::CorsairVengeance, "corsair-vengeance", "Corsair Vengeance (DDR4)",
         "DDR4",
         "Purani Vengeance line ka apna controller raasta hai, naye "
         "Corsair DRAM se alag pehchan aur alag template chahiye.",
         "Apne module se capture, template validate, phir gate.", -1, false},
        {Brand::GigabyteBoard2Dram, "gigabyte-board2-dram",
         "Gigabyte onboard lighting 2 DRAM", "DDR4/DDR5 (board-mediated)",
         "Yahan RAM ka rang motherboard ke controller ke zariye jata "
         "hai, seedha module par nahi — pehchan board ki hai, module "
         "ki nahi, is liye template board ke hisaab se bane ga.",
         "Board + module jodi par capture, phir gate.", -1, false},
        {Brand::HyperXDram, "hyperx-dram", "HyperX DRAM", "DDR4",
         "Module controller SMBus par per-LED rang leta hai; LED ginti "
         "model par munhasir hai, andaza nahi lagaya gaya.",
         "Apne module se capture, template validate, phir gate.", -1, false},
        {Brand::KingstonFury, "kingston-fury", "Kingston Fury (DDR4/DDR5)",
         "DDR4 + DDR5",
         "Fury line me controller SMBus par hai aur brightness mode "
         "capability ke tor par aati hai; DDR5 par SPD hub bhi bus "
         "saanjha karta hai, is liye SPD block yahan khaas ahem hai.",
         "Apne module se capture, template validate, phir gate.", -1, false},
        {Brand::Crucial, "crucial", "Crucial DRAM", "DDR4/DDR5",
         "Crucial/Micron modules ka controller SMBus par rang leta "
         "hai; model ke hisaab se LED ginti badalti hai.",
         "Apne module se capture, template validate, phir gate.", -1, false},
    };
    return modules;
}

const RamModule* findModule(Brand b) {
    for (const RamModule& m : ramModules())
        if (m.brand == b) return &m;
    return nullptr;
}

bool RamDriver::confirmIdentity(const ModuleIdentity& id) {
    identityOk_ = (identifyBrand(id) == module_.brand);
    return identityOk_;
}

std::vector<uint8_t> RamDriver::encodeStaticFrame(
    const std::vector<Rgb>& leds, int brightness, ColourOrder order) const {
    std::vector<Rgb> scaled;
    scaled.reserve(leds.size());
    for (Rgb c : leds) scaled.push_back(scaleBrightness(c, brightness));
    return packFrame(scaled, order);
}

WriteRefusal RamDriver::applyTemplate(ISmbusTransport* transport) const {
    if (!identityOk_) return WriteRefusal::IdentityNotConfirmed;
    if (!gate_.complete()) return WriteRefusal::GateIncomplete;
    return executeTemplate(transport, template_);
}

}  // namespace nrgb::ram
