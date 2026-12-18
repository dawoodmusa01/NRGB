#include "urgb/neuro_sdk.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace urgb::neuro {

// --- Rang / frame ------------------------------------------------------

const char* toString(ColourOrder order) {
    switch (order) {
        case ColourOrder::Rgb: return "RGB";
        case ColourOrder::Grb: return "GRB";
        case ColourOrder::Bgr: return "BGR";
        case ColourOrder::Rbg: return "RBG";
        case ColourOrder::Gbr: return "GBR";
        case ColourOrder::Brg: return "BRG";
    }
    return "RGB";
}

RgbColor scaleBrightness(RgbColor colour, int brightness) {
    const int b = std::clamp(brightness, 0, 100);
    auto scale = [b](uint8_t v) {
        return static_cast<uint8_t>((static_cast<int>(v) * b + 50) / 100);
    };
    return {scale(colour.r), scale(colour.g), scale(colour.b)};
}

std::vector<uint8_t> packFrame(const std::vector<RgbColor>& frame,
                               ColourOrder order) {
    std::vector<uint8_t> out;
    out.reserve(frame.size() * 3);
    for (const RgbColor& c : frame) {
        switch (order) {
            case ColourOrder::Rgb: out.insert(out.end(), {c.r, c.g, c.b}); break;
            case ColourOrder::Grb: out.insert(out.end(), {c.g, c.r, c.b}); break;
            case ColourOrder::Bgr: out.insert(out.end(), {c.b, c.g, c.r}); break;
            case ColourOrder::Rbg: out.insert(out.end(), {c.r, c.b, c.g}); break;
            case ColourOrder::Gbr: out.insert(out.end(), {c.g, c.b, c.r}); break;
            case ColourOrder::Brg: out.insert(out.end(), {c.b, c.r, c.g}); break;
        }
    }
    return out;
}

namespace {
// HSV se RGB, apna hisaab. h 0..1, s/v 0..1.
RgbColor hsvToRgb(double h, double s, double v) {
    h = h - std::floor(h);
    const double c = v * s;
    const double x = c * (1.0 - std::abs(std::fmod(h * 6.0, 2.0) - 1.0));
    const double m = v - c;
    double r = 0, g = 0, b = 0;
    const int sector = static_cast<int>(h * 6.0) % 6;
    switch (sector) {
        case 0: r = c; g = x; break;
        case 1: r = x; g = c; break;
        case 2: g = c; b = x; break;
        case 3: g = x; b = c; break;
        case 4: r = x; b = c; break;
        default: r = c; b = x; break;
    }
    auto byte = [](double d) {
        return static_cast<uint8_t>(std::clamp(std::round(d * 255.0), 0.0, 255.0));
    };
    return {byte(r + m), byte(g + m), byte(b + m)};
}

RgbColor lerpColour(RgbColor a, RgbColor b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto mix = [t](uint8_t x, uint8_t y) {
        return static_cast<uint8_t>(
            std::round(static_cast<double>(x) + (static_cast<double>(y) - x) * t));
    };
    return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}
}  // namespace

std::vector<RgbColor> renderFrame(const std::string& effect, int ledCount,
                                  RgbColor colour,
                                  const std::vector<RgbColor>& stops,
                                  double phase, int brightness) {
    if (ledCount <= 0) return {};
    const double p = phase - std::floor(phase);
    std::vector<RgbColor> frame(static_cast<size_t>(ledCount), RgbColor{0, 0, 0});
    if (effect == "off") {
        // sab band, frame waisa hi
    } else if (effect == "static") {
        std::fill(frame.begin(), frame.end(), colour);
    } else if (effect == "breathing") {
        const double level = 0.5 - 0.5 * std::cos(p * 2.0 * 3.141592653589793);
        const RgbColor c = scaleBrightness(colour, static_cast<int>(level * 100.0));
        std::fill(frame.begin(), frame.end(), c);
    } else if (effect == "rainbow" || effect == "wave") {
        for (int i = 0; i < ledCount; ++i) {
            const double h = p + static_cast<double>(i) / ledCount;
            frame[static_cast<size_t>(i)] = hsvToRgb(h, 1.0, 1.0);
        }
    } else if (effect == "comet") {
        const double head = p * ledCount;
        for (int i = 0; i < ledCount; ++i) {
            double behind = head - i;
            if (behind < 0) behind += ledCount;
            const double level = std::max(0.0, 1.0 - behind / 6.0);
            frame[static_cast<size_t>(i)] =
                scaleBrightness(colour, static_cast<int>(level * 100.0));
        }
    } else if (effect == "gradient") {
        if (stops.size() < 2) return {};
        for (int i = 0; i < ledCount; ++i) {
            const double t = ledCount == 1
                                 ? 0.0
                                 : static_cast<double>(i) / (ledCount - 1);
            const double pos = t * static_cast<double>(stops.size() - 1);
            const size_t idx = std::min(static_cast<size_t>(pos), stops.size() - 2);
            frame[static_cast<size_t>(i)] =
                lerpColour(stops[idx], stops[idx + 1], pos - static_cast<double>(idx));
        }
    } else if (effect == "colour-cycle" || effect == "color-cycle") {
        std::fill(frame.begin(), frame.end(), hsvToRgb(p, 1.0, 1.0));
    } else {
        return {};  // na-maloom effect: fake frame nahi
    }
    for (RgbColor& c : frame) c = scaleBrightness(c, brightness);
    return frame;
}

// --- Driver modules ----------------------------------------------------

const char* toString(OwnDriverState state) {
    switch (state) {
        case OwnDriverState::VerifiedOwn: return "VERIFIED OWN DRIVER";
        case OwnDriverState::OfficialSdkClient: return "OFFICIAL SDK CLIENT";
        case OwnDriverState::CaptureReady: return "CAPTURE READY";
        case OwnDriverState::DetectionOnly: return "DETECTION ONLY";
        case OwnDriverState::BlockedDangerous: return "BLOCKED (DANGEROUS)";
        case OwnDriverState::UnsupportedScope: return "UNSUPPORTED SCOPE";
    }
    return "DETECTION ONLY";
}

const char* toString(RiskClass risk) {
    switch (risk) {
        case RiskClass::Low: return "low";
        case RiskClass::Medium: return "medium";
        case RiskClass::High: return "high";
        case RiskClass::Critical: return "critical";
    }
    return "medium";
}

namespace {

struct MechanismRule {
    OwnDriverState state;
    RiskClass risk;
    bool vendorAppRequired;
    const char* mechanism;
    const char* nextStep;
    const char* danger;
};

// Har family ka mechanism, study ke baad apne alfaaz mein. Ye table
// hi woh "re-engineering" hai jo bina device ke ho sakti hai:
// transport, control ka raasta, khatra, aur promotion ka agla qadam.
// Packet bytes yahan jaan boojh kar nahi hain — woh sirf apne device
// ke capture se aayenge, kisi aur project se nahi.
const std::map<std::string, MechanismRule>& mechanismRules() {
    static const std::map<std::string, MechanismRule> rules = {
        {"asus-board-lighting-usb",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "USB HID motherboard/AIO controllers; sibling controllers of the verified 0B05:19AF family, zones differ per board.",
          "Own-board capture per exact PID, then promotion gate.",
          "Sibling PID is not the verified controller; sending the verified packet to it is a guess."}},
        {"asus-rog-peripherals",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "USB HID peripherals mediated by vendor motherboard utility service; sync state can override per-device lighting; legacy vendor lighting SDK is unmaintained.",
          "Own-device capture with sync on and off recorded separately.",
          "Onboard profile overwrite on save; capture volatile writes only."}},
        {"msi-board",
         {OwnDriverState::CaptureReady, RiskClass::High, true,
          "Motherboard EC/controller (board-code PIDs, newer common ID); host path varies by generation and is not publicly documented. MSI publishes a motherboard lighting SDK for motherboard/GPU/peripherals — licence and redistribution must be checked before any client ships. Zone layout is board-specific.",
          "Check motherboard lighting SDK licence first; own-board capture only if the board enumerates on USB, headers 5V vs 12V proven first. SMBus/EC-only boards stay grey.",
          "Wrong zone map can drive a 12V header as addressable or fight Motherboard Lighting Service ownership."}},
        {"gigabyte-board",
         {OwnDriverState::CaptureReady, RiskClass::High, true,
          "ITE-class lighting controller; internal USB or SMBus depending on board. Gigabyte advertises an onboard lighting SDK for motherboard digital lighting — availability and licence must be verified today. Header identity (5V ARGB vs 12V RGB) is per-board.",
          "Verify onboard lighting SDK availability/licence first; capture only on an own USB-enumerating board, each header proven before any colour write.",
          "Header voltage confusion is a hardware-damage class of error."}},
        {"asrock-board",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "Nuvoton lighting MCU; older boards SMBus-connected, newer USB-connected — generation-dependent. No public SDK found; onboard lighting sync app and UEFI RGB mode are the documented paths.",
          "USB generation: own-board capture per exact model. SMBus generation: never probe or scan the bus; detection only until vendor documentation exists.",
          "Shared controller ID does not mean shared zone layout."}},
        {"razer-rest",
         {OwnDriverState::OfficialSdkClient, RiskClass::Medium, true,
          "USB HID devices behind the Razer service; official vendor peripheral lighting SDK (REST) is the documented client path and is implemented in sdk_drivers.cpp (static/off).",
          "Physical test with Peripheral Lighting Service running; own-device capture only if a Peripheral Lighting Service-free path is ever required.",
          "Onboard profile overwrite if saving; volatile SDK effects only."}},
        {"corsair-sdk",
         {OwnDriverState::OfficialSdkClient, RiskClass::High, true,
          "USB HID peripherals/controllers behind vendor peripheral lighting service; official vendor peripheral lighting SDK DLL is the documented path. Commander-class units also carry fan/temperature control.",
          "Obtain SDK headers/licence, implement client, physical test; RAM stays on this path too.",
          "Fan/pump control shares the interface; lighting fields must be isolated from cooling fields."}},
        {"logitech-g",
         {OwnDriverState::CaptureReady, RiskClass::Medium, true,
          "USB HID / Lightspeed receiver behind Peripheral Lighting Service; LED Illumination SDK is partner-gated and needs Logitech software installed.",
          "Apply for partner SDK access or own-device capture per exact model.",
          "Onboard memory profile overwrite; wireless power saving changes behaviour."}},
        {"steelseries-gg",
         {OwnDriverState::CaptureReady, RiskClass::Medium, true,
          "USB HID behind Peripheral Lighting Service service; vendor peripheral SDK SDK is event/handler based over local HTTP, not free-form direct control for every device.",
          "Implement vendor peripheral SDK client for zone/bitmap handlers, test on exact model.",
          "User-customised handlers can override app lighting; Engine must run."}},
        {"hyperx-lighting",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "USB HID behind Peripheral Lighting Service (per-device) and vendor system lighting utility (sync); only one may control lighting at a time. No public SDK found.",
          "Own-device capture, each app separately, never both controlling.",
          "Dual-app control fight and onboard profile overwrite."}},
        {"hp-omen",
         {OwnDriverState::DetectionOnly, RiskClass::Medium, false,
          "USB HID keyboard behind vendor system lighting utility/vendor system lighting utility; no public SDK, exact PID not claimed.",
          "Exact model in hand, then capture; until then detection only.",
          "Guessed PID or packet can leave the controller needing a power cycle."}},
        {"cooler-master-fan-lighting",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "Mostly motherboard-header ARGB; USB controller/AIO models exist per-model.",
          "Header devices already work through the verified board; USB models need own capture.",
          "AIO pump/fan fields share the interface on USB models."}},
        {"nzxt-cooling",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "USB HID controllers/AIOs behind CAM; pump and fan control share the lighting interface.",
          "Own-device capture isolating lighting fields from pump/fan fields.",
          "A lighting write that touches pump/fan fields can stop cooling."}},
        {"lian-li-fan-lighting",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "USB HID fan/Strimer controllers behind Cooling & Fan Lighting Service; fan speed and lighting share the controller.",
          "Own-device capture isolating lighting from fan-speed fields.",
          "Fan-speed fields must never be written by a lighting driver."}},
        {"thermaltake-tt-rgb",
         {OwnDriverState::DetectionOnly, RiskClass::High, false,
          "USB fan/AIO controllers; TOUGHRAM is SMBus RAM and out of scope. No exact model ID claimed yet.",
          "Exact controller in hand, then capture.",
          "Fan/AIO fields share the interface; RAM path is SMBus-blocked."}},
        {"glorious-core",
         {OwnDriverState::BlockedDangerous, RiskClass::Medium, false,
          "USB HID mouse/keyboard; owner's Model O config READ is verified, writing changes EEPROM/profile. No public SDK found.",
          "Config backup first, then one careful write test with owner present.",
          "EEPROM/profile overwrite; streaming writes would wear and corrupt the profile."}},
        {"bloody-a4tech",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "USB HID keyboard/mouse behind fragmented per-model apps (peripheral-lighting for keyboards); owner's MS68 is in hand. No public SDK found.",
          "peripheral-lighting capture on the owner's MS68, one variable at a time, profile backup first.",
          "First software read can overwrite device defaults; macros/DPI share the profile."}},
        {"hyte-nexus",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "USB HID hub/AIO behind vendor hub software; fan/pump and lighting share the hub.",
          "Own-device capture isolating lighting fields.",
          "Cooling fields on the same interface."}},
        {"elgato-streamdeck",
         {OwnDriverState::UnsupportedScope, RiskClass::Low, false,
          "Key displays, not RGB lighting zones.",
          "None; out of lighting scope.",
          ""}},
        {"holtek-oem",
         {OwnDriverState::DetectionOnly, RiskClass::Medium, false,
          "Budget peripherals on shared Holtek OEM controllers; brand/model unprovable from VID alone.",
          "Exact model + label revision, then capture.",
          "Same VID, many incompatible firmwares."}},
        {"aoc-agon",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "USB HID peripherals behind vendor monitor utility; no public SDK found.",
          "Own-device capture per exact model.",
          "Onboard profile overwrite on save."}},
        {"alienware-dell",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "USB HID laptop/peripheral lighting behind vendor system lighting utility; zones model-specific.",
          "Own-device capture per exact model.",
          "Laptop zones and thermal profiles share the app."}},
        {"obinslab-anne",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "USB HID keyboard behind vendor keyboard utility; onboard profiles.",
          "Own-device capture with profile backup.",
          "EEPROM profile persistence."}},
        {"arctic-rgb",
         {OwnDriverState::DetectionOnly, RiskClass::Medium, false,
          "Serial-class LED controller; header voltage must be proven first.",
          "Exact controller in hand; prove 5V vs 12V before anything.",
          "Voltage confusion damages strips."}},
        {"areson-oem",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Shared OEM mouse controller across budget brands (Redragon class); exact PID identifies the model, protocol unverified.",
          "Own-device capture per exact PID/revision; photograph the label first.",
          "Near-identical revisions use different software; profile overwrite."}},
        {"cougar",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "USB HID peripherals behind vendor peripheral software; no public SDK found.",
          "Own-device capture per exact model.",
          "Onboard profile overwrite."}},
        {"creative-soundblaster",
         {OwnDriverState::DetectionOnly, RiskClass::Medium, false,
          "USB audio device with lighting; audio and lighting share the device.",
          "Own-device capture isolating lighting from audio fields.",
          "Audio configuration must not be disturbed."}},
        {"cryorig",
         {OwnDriverState::DetectionOnly, RiskClass::Medium, false,
          "Cooler lighting on a shared controller ID; identification only.",
          "Exact cooler in hand, then capture.",
          "Shared ID with unrelated controllers."}},
        {"drgb-airgoo",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "Standalone ARGB controllers; strip voltage and LED count are user wiring facts.",
          "Prove header voltage and LED count on the exact unit first.",
          "Wrong voltage or LED count damages strips or over-drives them."}},
        {"instant-mouse-oem",
         {OwnDriverState::DetectionOnly, RiskClass::Medium, false,
          "Shared OEM mouse controller across budget brands; identification only.",
          "Exact model/revision, then capture.",
          "Profile/DPI overwrite."}},
        {"intel-arc",
         {OwnDriverState::BlockedDangerous, RiskClass::High, false,
          "GPU lighting; I2C/USB path unverified here.",
          "Documented path or own-card analysis with owner present.",
          "GPU I2C also carries sensors/power telemetry; a wrong write risks the card."}},
        {"clevo-ionico",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Laptop keyboard/lightbar on ITE-class controller; zones model-specific.",
          "Own-laptop capture per exact model.",
          "Embedded-controller neighbours (fans/keys) share the platform."}},
        {"jginyue",
         {OwnDriverState::DetectionOnly, RiskClass::High, false,
          "Internal USB controllers on budget motherboards; identification only.",
          "Own-board capture proving headers first.",
          "Header voltage confusion."}},
        {"keychron-qmk",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "QMK/VIA open firmware: Raw HID config channel, VIA definition gives layout/lighting menus; RGB Matrix (per-key) and RGBLight (underglow) are separate subsystems. Not every Keychron is QMK/VIA.",
          "Read VIA definition + protocol version on the exact board; use volatile/direct mode only if firmware offers it.",
          "VIA writes persist in EEPROM; never stream persistent writes, wrong firmware can brick."}},
        {"lg-monitor",
         {OwnDriverState::DetectionOnly, RiskClass::Medium, false,
          "Monitor lighting behind vendor monitor utility; identification only.",
          "Exact monitor capture isolating lighting from display settings.",
          "Display settings share the channel."}},
        {"lego-dimensions",
         {OwnDriverState::UnsupportedScope, RiskClass::Low, false,
          "Toy base lighting; out of scope.",
          "None.",
          ""}},
        {"lenovo-laptop",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Laptop lighting behind vendor system utility; zones model-specific.",
          "Own-laptop capture per exact model.",
          "Thermal/power profiles share the app."}},
        {"mnt-reform",
         {OwnDriverState::DetectionOnly, RiskClass::Low, false,
          "Open-firmware keyboard; identification only.",
          "Use the open firmware's documented interface on the exact board.",
          ""}},
        {"sinowealth-oem",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Shared Sinowealth OEM keyboard controller (Genesis/Glorious class); identification only.",
          "Own-device capture per exact model; check read-back exists before trusting state.",
          "EEPROM profile persistence; some boards are write-only."}},
        {"sony-controller",
         {OwnDriverState::UnsupportedScope, RiskClass::Low, false,
          "Controller lightbar; out of lighting scope here.",
          "None.",
          ""}},
    };
    return rules;
}

// Catalog mein na hone wali families: Colorful, RAM, GPU, baaki.
// RAM/GPU ka khatra wajah ke saath band hai — yehi sach hai.
struct ExtraModule {
    const char* familyId;
    const char* displayName;
    const char* manufacturer;
    std::vector<std::string> categories;
    const char* transport;
    MechanismRule rule;
};

const std::vector<ExtraModule>& extraModules() {
    static const std::vector<ExtraModule> extras = {
        {"asus-board-lighting-verified", "ASUS motherboard lighting (0B05:19AF)", "ASUS",
         {"motherboard"}, "usb-hid",
         {OwnDriverState::VerifiedOwn, RiskClass::Low, false,
          "Own direct USB HID driver (board_lighting_driver.cpp), mechanism analysed on the owner's board and verified by the owner: all lights, colours, effects and speeds work. No vendor app, no Windows lighting service.",
          "Keep verified; sibling boards join one at a time through the gate.",
          ""}},
        {"colorful-board", "Colorful vendor motherboard line motherboards", "Colorful",
         {"motherboard"}, "usb-hid",
         {OwnDriverState::DetectionOnly, RiskClass::High, false,
          "Proprietary motherboard lighting; controller identity not proven here.",
          "Own-board identification and capture before any claim.",
          "Header voltage/zone guessing damages hardware."}},
        {"deepcool", "DeepCool controllers/AIO", "DeepCool",
         {"controller", "aio", "fan"}, "usb-hid",
         {OwnDriverState::DetectionOnly, RiskClass::High, false,
          "ARGB controllers and AIO lighting; most units are header-driven, USB models per-model.",
          "Header units work through the verified board; USB models need own capture.",
          "Pump/fan fields on USB AIO models."}},
        {"redragon", "Redragon peripherals", "Redragon",
         {"keyboard", "mouse"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Per-model vendor app, Fn-key lighting without software; revisions share names across incompatible software. No public SDK found.",
          "Photograph label revision, capture wired first, profile backup.",
          "Wrong-revision software misconfigures; onboard profile overwrite."}},
        {"corsair-ram", "Corsair Vengeance RGB RAM", "Corsair",
         {"ram"}, "smbus",
         {OwnDriverState::OfficialSdkClient, RiskClass::Critical, true,
          "RAM lighting lives on SMBus; the only documented path is the official vendor peripheral lighting SDK with vendor peripheral lighting service running. N/RGB never writes SMBus itself.",
          "vendor peripheral lighting SDK headers/licence, client implementation, physical test.",
          "Direct SMBus writes share the bus with SPD EEPROM; a wrong write can corrupt memory identity or hang the bus so the machine may not boot."}},
        {"gskill-ram", "G.SKILL Trident Z RGB RAM", "G.SKILL",
         {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "SMBus RAM lighting, undocumented register map; owner's own Trident Z5 Neo is in this class.",
          "Documented vendor path only; no direct SMBus driver will be written.",
          "SPD corruption / bus hang / no-boot risk on the owner's own memory. Some boards ask for BIOS SPD Write enabled for vendor RAM software; N/RGB never requires it and should warn if it is on."}},
        {"kingston-ram", "Kingston FURY RGB RAM", "Kingston",
         {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "SMBus RAM lighting, undocumented.",
          "Documented vendor path only.",
          "SPD corruption / bus hang risk."}},
        {"adata-ram", "ADATA XPG RGB RAM", "ADATA",
         {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "SMBus RAM lighting, undocumented.",
          "Documented vendor path only.",
          "SPD corruption / bus hang risk."}},
        {"teamgroup-ram", "TEAMGROUP T-Force RGB RAM", "TEAMGROUP",
         {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "SMBus RAM lighting, undocumented.",
          "Documented vendor path only.",
          "SPD corruption / bus hang risk."}},
        {"geil-ram", "GeIL RGB RAM", "GeIL",
         {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "SMBus RAM lighting, undocumented.",
          "Documented vendor path only.",
          "SPD corruption / bus hang risk."}},
        {"patriot-ram", "Patriot Viper RGB RAM", "Patriot",
         {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "SMBus RAM lighting, undocumented.",
          "Documented vendor path only.",
          "SPD corruption / bus hang risk."}},
        {"crucial-ram", "Crucial Ballistix RGB RAM", "Crucial",
         {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "SMBus RAM lighting; no documented path.",
          "None; detection only.",
          "SPD corruption / bus hang risk."}},
        {"klevv-ram", "KLEVV RGB RAM", "KLEVV",
         {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "SMBus RAM lighting; no documented path.",
          "None; detection only.",
          "SPD corruption / bus hang risk."}},
        {"gpu-lighting", "GPU lighting (EVGA/MSI/ASUS/Gigabyte/Zotac/Palit)", "GPU vendors",
         {"gpu"}, "i2c",
         {OwnDriverState::BlockedDangerous, RiskClass::High, false,
          "GPU lighting controllers sit on I2C/USB paths shared with sensors and power telemetry; per-vendor and undocumented here. Owner's EVGA GTX 960 is detection only.",
          "Documented vendor path (MSI/ASUS/Gigabyte SDKs, licence check first), 5V ARGB sync cable where the card offers one (Palit/Zotac class — far safer, follows the verified header), or own-card analysis with owner present.",
          "A wrong I2C write risks sensors/power state on an expensive card."}},
        {"header-argb", "Fans/strips on motherboard ARGB headers", "Generic",
         {"fan", "led-strip"}, "header",
         {OwnDriverState::VerifiedOwn, RiskClass::Low, false,
          "Header devices are driven by the motherboard controller; on the verified ASUS board they work through the own motherboard lighting driver.",
          "Per-board verification as new boards pass the gate.",
          "5V ARGB vs 12V RGB must never be confused when wiring."}},
        // --- Merged staging modules (2026-12-14): RAM, peripherals,
        // smart lights, motherboard families. Code present in
        // cpp/src/modules + motherboard_drivers.cpp; status honest.
        {"ram-corsair-dram", "Corsair DRAM (DDR4/DDR5) module", "Corsair", {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "Own module merged: SMBIOS identity, colour encoder, SPD hard-block, template gate. No validated template, no kernel SMBus transport yet.",
          "Own-module capture with owner present; never on the owner's RAM.", "SPD corruption / no-boot if miswritten."}},
        {"ram-corsair-vengeance", "Corsair Vengeance (DDR4) module", "Corsair", {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "Own module merged with SPD hard-block and template gate.", "Own-module capture.", "SPD risk."}},
        {"ram-gigabyte-board2", "Gigabyte onboard lighting 2 DRAM module", "Gigabyte", {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "Own module merged; colour routes via board controller identity.", "Own-board capture.", "SPD risk."}},
        {"ram-hyperx", "HyperX DRAM (DDR4) module", "HyperX", {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "Own module merged with SPD hard-block; LED count model-specific, never guessed.", "Own-module capture.", "SPD risk."}},
        {"ram-kingston-fury", "Kingston Fury (DDR4/DDR5) module", "Kingston", {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "Own module merged; DDR5 SPD hub shares bus so SPD block is critical.", "Own-module capture.", "SPD risk."}},
        {"ram-crucial", "Crucial DRAM module", "Crucial", {"ram"}, "smbus",
         {OwnDriverState::BlockedDangerous, RiskClass::Critical, false,
          "Own module merged with SPD hard-block and template gate.", "Own-module capture.", "SPD risk."}},
        {"peri-glorious", "Glorious Model O module", "Glorious", {"mouse"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Own module merged: capabilities as data, colour encoder, profile-backup gate. RGB only, DPI untouched.",
          "One careful RGB-only write test with owner present.", "Profile memory overwrite."}},
        {"peri-logitech", "Logitech peripherals module", "Logitech", {"keyboard", "mouse", "headset"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Own module merged, capabilities PendingCapture, no fake Supported claim.", "Own-device capture per model.", "Onboard profile overwrite."}},
        {"peri-steelseries", "SteelSeries peripherals module", "SteelSeries", {"keyboard", "mouse", "headset"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Own module merged, capabilities as data.", "Own-device capture per model.", "Profile overwrite."}},
        {"peri-hyperx", "HyperX peripherals module", "HyperX", {"keyboard", "mouse"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Own module merged, capabilities as data.", "Own-device capture per model.", "Profile overwrite."}},
        {"peri-redragon-module", "Redragon module (merged)", "Redragon", {"keyboard", "mouse"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Own module merged; revision identity required.", "Label revision + wired capture.", "Wrong-revision misconfiguration."}},
        {"smart-hue", "Philips Hue module", "Philips", {"smart-light"}, "network",
         {OwnDriverState::CaptureReady, RiskClass::Low, false,
          "Own module merged: pairing/key auth model, colour encoder, real result reporting.", "Bridge pairing test on own network.", "Unauthenticated local control on some ecosystems; labelled."}},
        {"smart-lifx", "LIFX module", "LIFX", {"smart-light"}, "network",
         {OwnDriverState::CaptureReady, RiskClass::Low, false,
          "Own module merged, local network control model.", "Own-bulb test.", "No local auth; labelled."}},
        {"smart-nanoleaf", "Nanoleaf module", "Nanoleaf", {"smart-light"}, "network",
         {OwnDriverState::CaptureReady, RiskClass::Low, false,
          "Own module merged, pairing-token auth model.", "Own-panel pairing test.", ""}},
        {"smart-yeelight", "Yeelight module", "Yeelight", {"smart-light"}, "network",
         {OwnDriverState::CaptureReady, RiskClass::Low, false,
          "Own module merged, local control model.", "Own-bulb test.", "No local auth; labelled."}},
        {"smart-govee", "Govee module", "Govee", {"smart-light"}, "network",
         {OwnDriverState::CaptureReady, RiskClass::Low, false,
          "Own module merged, local control model.", "Own-device test.", "No local auth; labelled."}},
        {"smart-wiz", "WiZ module", "WiZ", {"smart-light"}, "network",
         {OwnDriverState::CaptureReady, RiskClass::Low, false,
          "Own module merged, local control model.", "Own-bulb test.", "No local auth; labelled."}},
        {"smart-kasa", "Kasa module", "TP-Link", {"smart-light"}, "network",
         {OwnDriverState::CaptureReady, RiskClass::Low, false,
          "Own module merged, local control model.", "Own-device test.", ""}},
        {"smart-hyperx-mic", "HyperX microphone module", "HyperX", {"microphone"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Own module merged for mic ring/logo lighting; audio settings untouched.", "Own-mic capture.", "Audio profile neighbours."}},
        {"mb-msi", "MSI motherboard module", "MSI", {"motherboard"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "Own motherboard module merged: zones/modes/capabilities, encoder, gate. Friends' MSI boards recognised; command only after exact-controller capture + owner-present test.",
          "Capture on an MSI board with its owner present.", "SMBus variants dangerous; USB identity first."}},
        {"mb-gigabyte", "Gigabyte motherboard module", "Gigabyte", {"motherboard"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "Own motherboard module merged with gate; USB/SMBus variants separate identities.",
          "Capture on a Gigabyte board with its owner present.", "SMBus variant risk."}},
        {"mb-asrock", "ASRock motherboard module", "ASRock", {"motherboard"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::High, false,
          "Own motherboard module merged with gate.",
          "Capture on an ASRock board with its owner present.", "Header/zone guessing."}},
        {"mb-asus-family", "ASUS motherboard lighting family module", "ASUS", {"motherboard"}, "usb-hid",
         {OwnDriverState::CaptureReady, RiskClass::Medium, false,
          "Family module merged; only verified 0B05:19AF receives commands today, siblings join through gate.",
          "Per-controller verification.", ""}},
    };
    return extras;
}

}  // namespace

const std::vector<NeuroDriverModule>& neuroDriverModules() {
    static const std::vector<NeuroDriverModule> modules = [] {
        std::vector<NeuroDriverModule> out;
        for (const ExtraModule& e : extraModules()) {
            NeuroDriverModule m;
            m.familyId = e.familyId;
            m.displayName = e.displayName;
            m.manufacturer = e.manufacturer;
            m.categories = e.categories;
            m.transport = e.transport;
            m.state = e.rule.state;
            m.risk = e.rule.risk;
            m.vendorAppRequired = e.rule.vendorAppRequired;
            m.controllableToday = e.rule.state == OwnDriverState::VerifiedOwn;
            m.mechanism = e.rule.mechanism;
            m.nextStep = e.rule.nextStep;
            m.danger = e.rule.danger;
            out.push_back(std::move(m));
        }
        for (const DriverFamilyDescriptor& fam : driverFamilyCatalog()) {
            NeuroDriverModule m;
            m.familyId = fam.familyId;
            m.displayName = fam.displayName;
            m.manufacturer = fam.manufacturer;
            m.categories = fam.categories;
            m.transport = toString(fam.transport);
            const auto it = mechanismRules().find(fam.familyId);
            if (it != mechanismRules().end()) {
                m.state = it->second.state;
                m.risk = it->second.risk;
                m.vendorAppRequired = it->second.vendorAppRequired;
                m.mechanism = it->second.mechanism;
                m.nextStep = it->second.nextStep;
                m.danger = it->second.danger;
            } else {
                m.state = OwnDriverState::DetectionOnly;
                m.mechanism = fam.researchNote;
                m.nextStep = "Mechanism study, then own-device capture.";
            }
            // Catalog family kabhi controllable nahi: verified sirf
            // ASUS 19AF hai, jo extra module mein alag hai.
            m.controllableToday = false;
            out.push_back(std::move(m));
        }
        return out;
    }();
    return modules;
}

const NeuroDriverModule* findNeuroModule(const std::string& familyId) {
    for (const NeuroDriverModule& m : neuroDriverModules())
        if (m.familyId == familyId) return &m;
    return nullptr;
}

NeuroSdkSummary neuroSdkSummary() {
    NeuroSdkSummary s;
    for (const NeuroDriverModule& m : neuroDriverModules()) {
        ++s.total;
        switch (m.state) {
            case OwnDriverState::VerifiedOwn: ++s.verifiedOwn; break;
            case OwnDriverState::OfficialSdkClient: ++s.officialSdkClient; break;
            case OwnDriverState::CaptureReady: ++s.captureReady; break;
            case OwnDriverState::DetectionOnly: ++s.detectionOnly; break;
            case OwnDriverState::BlockedDangerous: ++s.blockedDangerous; break;
            case OwnDriverState::UnsupportedScope: ++s.unsupportedScope; break;
        }
        if (m.controllableToday) ++s.controllableToday;
    }
    return s;
}

// --- Workbench ---------------------------------------------------------

const char* toString(ByteRole role) {
    switch (role) {
        case ByteRole::Constant: return "constant";
        case ByteRole::ColourRed: return "colour-red";
        case ByteRole::ColourGreen: return "colour-green";
        case ByteRole::ColourBlue: return "colour-blue";
        case ByteRole::ColourRedInverted: return "colour-red-inverted";
        case ByteRole::ColourGreenInverted: return "colour-green-inverted";
        case ByteRole::ColourBlueInverted: return "colour-blue-inverted";
        case ByteRole::ChecksumSum: return "checksum-sum";
        case ByteRole::ChecksumXor: return "checksum-xor";
        case ByteRole::Counter: return "counter";
        case ByteRole::UnknownChanging: return "unknown-changing";
    }
    return "unknown-changing";
}

CaptureAnalysis analyzeCaptures(const std::vector<CaptureSample>& samples) {
    CaptureAnalysis out;
    if (samples.size() < 3) {
        out.error = "capture set chhota hai: kam az kam 3 samples chahiye "
                    "(off + 2 rang), andaza tajziya nahi hota";
        return out;
    }
    const size_t len = samples[0].bytes.size();
    if (len == 0) {
        out.error = "capture khaali hai";
        return out;
    }
    for (const CaptureSample& s : samples) {
        if (s.bytes.size() != len) {
            out.error = "captures do not all have the same length; give captures of one "
                        "command, analyse different commands separately";
            return out;
        }
    }
    std::set<uint32_t> distinctColours;
    int coloured = 0;
    for (const CaptureSample& s : samples) {
        if (!s.hasColour) continue;
        ++coloured;
        distinctColours.insert((static_cast<uint32_t>(s.requested.r) << 16) |
                               (static_cast<uint32_t>(s.requested.g) << 8) |
                               s.requested.b);
    }
    if (coloured < 2 || distinctColours.size() < 2) {
        out.error = "kam az kam 2 alag rang ke captures chahiye, warna "
                    "rang wali byte pehchani nahi ja sakti";
        return out;
    }
    if (distinctColours.count(0) == 0)
        out.warnings.push_back(
            "off (kala rang) capture nahi hai; off command alag ho sakta hai");
    if (samples.size() < 4)
        out.warnings.push_back(
            "sirf 3 samples hain; 4+ (off, laal, hara, neela) zyada pakka hai");

    out.ok = true;
    out.packetLength = len;
    out.roles.assign(len, ByteRole::UnknownChanging);

    auto channelOf = [](RgbColor c, int ch) -> uint8_t {
        return ch == 0 ? c.r : (ch == 1 ? c.g : c.b);
    };

    for (size_t off = 0; off < len; ++off) {
        bool constant = true;
        for (const CaptureSample& s : samples)
            if (s.bytes[off] != samples[0].bytes[off]) constant = false;
        if (constant) {
            out.roles[off] = ByteRole::Constant;
            ++out.constantBytes;
            continue;
        }
        // Rang wali byte: har coloured sample mein channel ke barabar
        // (ya ulta 255-v), aur channel asal mein badla bhi ho.
        bool matched = false;
        for (int ch = 0; ch < 3 && !matched; ++ch) {
            for (int inverted = 0; inverted < 2 && !matched; ++inverted) {
                bool all = true;
                std::set<uint8_t> seen;
                for (const CaptureSample& s : samples) {
                    if (!s.hasColour) continue;
                    const uint8_t want = inverted
                                             ? static_cast<uint8_t>(255 - channelOf(s.requested, ch))
                                             : channelOf(s.requested, ch);
                    seen.insert(want);
                    if (s.bytes[off] != want) all = false;
                }
                if (all && seen.size() >= 2) {
                    static const ByteRole plain[3] = {ByteRole::ColourRed,
                                                      ByteRole::ColourGreen,
                                                      ByteRole::ColourBlue};
                    static const ByteRole inv[3] = {ByteRole::ColourRedInverted,
                                                    ByteRole::ColourGreenInverted,
                                                    ByteRole::ColourBlueInverted};
                    out.roles[off] = inverted ? inv[ch] : plain[ch];
                    ++out.colourBytes;
                    matched = true;
                }
            }
        }
        if (matched) continue;
        // Checksum: pehli bytes ka sum/xor, har sample mein.
        if (off > 0) {
            bool sumOk = true, xorOk = true;
            for (const CaptureSample& s : samples) {
                uint32_t sum = 0;
                uint8_t xr = 0;
                for (size_t i = 0; i < off; ++i) {
                    sum += s.bytes[i];
                    xr = static_cast<uint8_t>(xr ^ s.bytes[i]);
                }
                if (static_cast<uint8_t>(sum & 0xFF) != s.bytes[off]) sumOk = false;
                if (xr != s.bytes[off]) xorOk = false;
            }
            if (sumOk || xorOk) {
                out.roles[off] = sumOk ? ByteRole::ChecksumSum : ByteRole::ChecksumXor;
                ++out.checksumBytes;
                continue;
            }
        }
        // Counter: har agla capture +1 (mod 256).
        bool counter = samples.size() >= 3;
        for (size_t i = 1; i < samples.size(); ++i) {
            if (static_cast<uint8_t>(samples[i - 1].bytes[off] + 1) !=
                samples[i].bytes[off])
                counter = false;
        }
        if (counter) {
            out.roles[off] = ByteRole::Counter;
            continue;
        }
        out.roles[off] = ByteRole::UnknownChanging;
        ++out.unknownChangingBytes;
    }

    // Colour order: pehli teen colour bytes kis tartib mein aayin.
    std::string order;
    std::set<char> seenChannels;
    for (ByteRole role : out.roles) {
        char ch = 0;
        if (role == ByteRole::ColourRed || role == ByteRole::ColourRedInverted) ch = 'R';
        if (role == ByteRole::ColourGreen || role == ByteRole::ColourGreenInverted) ch = 'G';
        if (role == ByteRole::ColourBlue || role == ByteRole::ColourBlueInverted) ch = 'B';
        if (ch && !seenChannels.count(ch)) {
            seenChannels.insert(ch);
            order += ch;
        }
    }
    out.colourOrder = order.size() == 3 ? order : "unknown";
    if (out.colourBytes == 0)
        out.warnings.push_back(
            "koi rang wali byte nahi mili; shayad rang scaled hai ya "
            "command alag hai — brightness sabit rakh kar dobara capture lo");
    if (out.unknownChangingBytes > 0)
        out.warnings.push_back(
            "kuch bytes badalti hain lekin kirdar pakka nahi; template "
            "nahi banega jab tak ye samajh na aaye");
    return out;
}

PacketTemplate buildTemplate(const CaptureAnalysis& analysis,
                             const CaptureSample& reference) {
    PacketTemplate t;
    if (!analysis.ok) {
        t.error = "analysis is not certain: " + analysis.error;
        return t;
    }
    if (reference.bytes.size() != analysis.packetLength) {
        t.error = "reference capture length does not match the analysis";
        return t;
    }
    if (analysis.unknownChangingBytes > 0) {
        t.error = "there is an unknown changing byte; a template would be a guess, refused";
        return t;
    }
    if (analysis.colourBytes == 0) {
        t.error = "no colour byte found; the template cannot send colour";
        return t;
    }
    t.valid = true;
    t.base = reference.bytes;
    t.roles = analysis.roles;
    return t;
}

std::vector<uint8_t> PacketTemplate::render(RgbColor colour) const {
    if (!valid) return {};
    std::vector<uint8_t> out = base;
    for (size_t i = 0; i < out.size() && i < roles.size(); ++i) {
        switch (roles[i]) {
            case ByteRole::ColourRed: out[i] = colour.r; break;
            case ByteRole::ColourGreen: out[i] = colour.g; break;
            case ByteRole::ColourBlue: out[i] = colour.b; break;
            case ByteRole::ColourRedInverted:
                out[i] = static_cast<uint8_t>(255 - colour.r); break;
            case ByteRole::ColourGreenInverted:
                out[i] = static_cast<uint8_t>(255 - colour.g); break;
            case ByteRole::ColourBlueInverted:
                out[i] = static_cast<uint8_t>(255 - colour.b); break;
            default: break;
        }
    }
    // Checksum rang ke baad dobara, tartib se.
    for (size_t i = 0; i < out.size() && i < roles.size(); ++i) {
        if (roles[i] == ByteRole::ChecksumSum) {
            uint32_t sum = 0;
            for (size_t j = 0; j < i; ++j) sum += out[j];
            out[i] = static_cast<uint8_t>(sum & 0xFF);
        } else if (roles[i] == ByteRole::ChecksumXor) {
            uint8_t xr = 0;
            for (size_t j = 0; j < i; ++j)
                xr = static_cast<uint8_t>(xr ^ out[j]);
            out[i] = xr;
        }
    }
    return out;
}

// --- Promotion gate ------------------------------------------------------

PromotionDecision evaluatePromotion(const PromotionEvidence& e) {
    PromotionDecision d;
    if (!e.exactIdentity) d.missing.push_back("exact identity (VID/PID/interface/model)");
    if (!e.captureSetComplete)
        d.missing.push_back("capture set (off + 3 colours + brightness, one variable at a time)");
    if (!e.templateValidated)
        d.missing.push_back("workbench template validated, no unknown changing byte");
    if (!e.mockTestsPass) d.missing.push_back("mock tests pass");
    if (!e.physicalTestOwnerPresent)
        d.missing.push_back("physical test with owner present");
    if (!e.restoreVerified) d.missing.push_back("restore verified");
    if (!e.volatileOnly)
        d.missing.push_back("volatile-only writes proven (no EEPROM/flash streaming)");
    d.controllable = d.missing.empty();
    return d;
}

}  // namespace urgb::neuro
