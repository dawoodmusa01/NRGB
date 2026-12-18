#include "urgb/motherboard_drivers.hpp"
#include <algorithm>
#include <cstring>

// N/RGB motherboard drivers — our own implementation. Protocol facts
// studied from the External Lighting Controller (GPL) extraction, re-expressed here in
// our own structures and builders; no copied code. See header note.
namespace urgb::motherboard {
namespace {

std::vector<ModeCapability> standardModes(bool hwBrightness) {
    return {{"static", true, false, hwBrightness, false},
            {"breathing", true, true, hwBrightness, false},
            {"rainbow", false, true, hwBrightness, true},
            {"direct", true, false, hwBrightness, false},
            {"off", false, false, false, false}};
}

uint8_t clampByte(int v) {
    return static_cast<uint8_t>(std::clamp(v, 0, 255));
}
int clampPct(int v) { return std::clamp(v, 0, 100); }

void putU16(std::vector<uint8_t>& b, size_t off, uint16_t v) {
    b[off] = static_cast<uint8_t>(v & 0xFF);
    b[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}
void putU32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
    for (int i = 0; i < 4; ++i)
        b[off + i] = static_cast<uint8_t>((v >> (8 * i)) & 0xFF);
}

}  // namespace

const std::vector<Family>& families() {
    static const std::vector<Family> f = {
        {"asus-board-lighting", "ASUS", "motherboard lighting", "usb-hid", true,
         {"onboard", "argb-header-1", "argb-header-2", "argb-header-3", "rgb-12v"},
         standardModes(false),
         "Verified controller 0B05:19AF only; sibling ASUS controllers join one at a time through the gate.",
         DriverState::Verified, true},
        {"msi-board", "MSI", "Motherboard Lighting Service", "usb-hid", false,
         {"onboard", "jrainbow", "jrgb-12v"}, standardModes(false),
         "Own driver implemented (EXPERIMENTAL); owner-present physical test on the exact board still required before VERIFIED.",
         DriverState::Experimental, true},
        {"gigabyte-board", "Gigabyte", "onboard lighting", "usb-hid", false,
         {"onboard", "d-led", "rgb-12v"}, standardModes(false),
         "Own driver implemented for ITE USB controllers (EXPERIMENTAL); SMBus variants are separate identities and stay refused; owner-present test required before VERIFIED.",
         DriverState::Experimental, true},
        {"asrock-board", "ASRock", "onboard lighting", "usb-hid", false,
         {"onboard", "argb-header", "rgb-12v"}, standardModes(false),
         "Own driver implemented for the USB controller (EXPERIMENTAL); SMBus generation stays refused; owner-present test required before VERIFIED.",
         DriverState::Experimental, true},
        {"colorful-board", "Colorful", "vendor motherboard lighting", "usb-hid", false,
         {"onboard", "argb-header"}, standardModes(false),
         "No established controller identity or packet facts in the reference material; capture on a real Colorful board required — nothing is invented.",
         DriverState::PendingCapture, false},
    };
    return f;
}

const Family* findFamily(const std::string& id) {
    for (const Family& fam : families())
        if (fam.id == id) return &fam;
    return nullptr;
}

std::vector<uint8_t> encodeFrame(const std::vector<RgbColor>& frame, int brightness) {
    const int b = clampPct(brightness);
    std::vector<uint8_t> out;
    out.reserve(frame.size() * 3);
    for (RgbColor c : frame) {
        auto s = [b](uint8_t v) { return static_cast<uint8_t>((v * b + 50) / 100); };
        out.insert(out.end(), {s(c.r), s(c.g), s(c.b)});
    }
    return out;
}

ApplyResult applyGate(const Family& family, bool templateValidated, bool ownerPresent) {
    if (family.state == DriverState::PendingCapture ||
        !family.packetBuilderImplemented)
        return {false, family.vendor +
                           " driver has no validated packet template yet: " +
                           family.gateReason};
    if (!templateValidated)
        return {false, "No validated write template for this exact controller; nothing sent."};
    if (!ownerPresent)
        return {false, "First write on a new controller happens with the owner present; nothing sent."};
    if (family.state == DriverState::Experimental)
        return {true, "EXPERIMENTAL gate open: implemented driver, owner present, "
                      "physical test on this exact board still pending."};
    return {true, "Gate open."};
}

// ---------------------------------------------------------------------------
// Identities. Exact VID/PID sets from our identification catalogue
// (data/device-database.json). A board whose controller is not in
// this list never receives a packet from this module.
// ---------------------------------------------------------------------------
const std::vector<ControllerIdentity>& identitiesFor(const std::string& familyId) {
    static const std::vector<ControllerIdentity> asus = {
        {0x0B05, 0x19AF, "ASUS motherboard LED controller (TUF GAMING B850M-E WIFI, verified)"},
    };
    static const std::vector<ControllerIdentity> msi = {
        {0x1462, 0x1720, "Motherboard Lighting Service controller MS-1720"},
        {0x1462, 0x7B12, "Motherboard Lighting Service controller MS-7B12"},
        {0x1462, 0x7B16, "Motherboard Lighting Service controller MS-7B16"},
        {0x1462, 0x7B17, "Motherboard Lighting Service controller MS-7B17"},
        {0x1462, 0x7B18, "Motherboard Lighting Service controller MS-7B18"},
        {0x1462, 0x7B50, "Motherboard Lighting Service controller MS-7B50"},
        {0x1462, 0x7B85, "Motherboard Lighting Service controller MS-7B85"},
        {0x1462, 0x7B92, "Motherboard Lighting Service controller MS-7B92"},
        {0x1462, 0x7B93, "Motherboard Lighting Service controller MS-7B93"},
        {0x1462, 0x7C02, "Motherboard Lighting Service controller MS-7C02"},
        {0x1462, 0x7C34, "Motherboard Lighting Service controller MS-7C34"},
        {0x1462, 0x7C35, "Motherboard Lighting Service controller MS-7C35"},
        {0x1462, 0x7C36, "Motherboard Lighting Service controller MS-7C36"},
        {0x1462, 0x7C37, "Motherboard Lighting Service controller MS-7C37"},
        {0x1462, 0x7C56, "Motherboard Lighting Service controller (B550-A PRO class)"},
        {0x1462, 0x7C59, "Motherboard Lighting Service controller MS-7C59"},
        {0x1462, 0x7C60, "Motherboard Lighting Service controller MS-7C60"},
        {0x1462, 0x7C67, "Motherboard Lighting Service controller MS-7C67"},
        {0x1462, 0x7C71, "Motherboard Lighting Service controller MS-7C71"},
        {0x1462, 0x7C73, "Motherboard Lighting Service controller MS-7C73"},
        {0x1462, 0x7C75, "Motherboard Lighting Service controller MS-7C75"},
        {0x1462, 0x7C76, "Motherboard Lighting Service controller MS-7C76"},
        {0x1462, 0x7C77, "Motherboard Lighting Service controller MS-7C77"},
        {0x1462, 0x7C79, "Motherboard Lighting Service controller MS-7C79"},
        {0x1462, 0x7C80, "Motherboard Lighting Service controller MS-7C80"},
        {0x1462, 0x7C81, "Motherboard Lighting Service controller MS-7C81"},
        {0x1462, 0x7C82, "Motherboard Lighting Service controller MS-7C82"},
        {0x1462, 0x7C83, "Motherboard Lighting Service controller MS-7C83"},
        {0x1462, 0x7C84, "Motherboard Lighting Service controller MS-7C84"},
        {0x1462, 0x7C86, "Motherboard Lighting Service controller MS-7C86"},
        {0x1462, 0x7C87, "Motherboard Lighting Service controller MS-7C87"},
        {0x1462, 0x7C90, "Motherboard Lighting Service controller MS-7C90"},
        {0x1462, 0x7C91, "Motherboard Lighting Service controller MS-7C91"},
        {0x1462, 0x7C92, "Motherboard Lighting Service controller MS-7C92"},
        {0x1462, 0x7C94, "Motherboard Lighting Service controller (MAG B550M MORTAR MAX WIFI class)"},
        {0x1462, 0x7C95, "Motherboard Lighting Service controller (B550M PRO-VDH class)"},
        {0x1462, 0x7D75, "Motherboard Lighting Service controller (MAG B650 TOMAHAWK WIFI class)"},
        {0x1462, 0x7D76, "Motherboard Lighting Service controller (MAG B650M MORTAR WIFI class)"},
        {0x1462, 0x7E03, "Motherboard Lighting Service controller (MPG Z790I EDGE WIFI class)"},
        {0x0DB0, 0x0076, "Motherboard Lighting Service controller (newer common ID)"},
    };
    static const std::vector<ControllerIdentity> gigabyte = {
        {0x048D, 0x5702, "Gigabyte onboard lighting ITE IT5702 controller"},
        {0x048D, 0x5711, "Gigabyte onboard lighting ITE IT5711 controller"},
        {0x048D, 0x8297, "Gigabyte onboard lighting ITE IT8297 controller"},
        {0x048D, 0x8950, "Gigabyte onboard lighting ITE IT8950 controller"},
    };
    static const std::vector<ControllerIdentity> asrock = {
        {0x26CE, 0x01A2, "ASRock onboard lighting LED Controller (USB)"},
    };
    static const std::vector<ControllerIdentity> none;
    if (familyId == "asus-board-lighting") return asus;
    if (familyId == "msi-board") return msi;
    if (familyId == "gigabyte-board") return gigabyte;
    if (familyId == "asrock-board") return asrock;
    return none;  // Colorful: no established identity — pending capture
}

const ControllerIdentity* matchIdentity(const std::string& familyId,
                                        uint16_t vid, uint16_t pid) {
    for (const auto& id : identitiesFor(familyId))
        if (id.vid == vid && id.pid == pid) return &id;
    return nullptr;
}

// ---------------------------------------------------------------------------
// Zones. 5V addressable headers, 12V analogue headers and onboard
// zones are distinct kinds and are never driven through each other's
// packet shape.
// ---------------------------------------------------------------------------
namespace {

std::vector<ZoneDef> msiZones(int featureReportLength) {
    using K = HeaderKind;
    if (featureReportLength >= 761) {
        // Per-LED generation: addressable headers only.
        return {{"jargb1", "JARGB1 (5V addressable)", K::Addressable5V, 1},
                {"jargb2", "JARGB2 (5V addressable)", K::Addressable5V, 2},
                {"jargb3", "JARGB3 (5V addressable)", K::Addressable5V, 3},
                {"jaf", "JAF (5V addressable)", K::Addressable5V, 4},
                {"jpipe1", "JPIPE1 (onboard)", K::Onboard, 5}};
    }
    std::vector<ZoneDef> z = {
        {"jrgb1", "JRGB1 (12V analogue)", K::Analog12V, 1},
        {"jrainbow1", "JRAINBOW1 (5V addressable)", K::Addressable5V, 8},
        {"onboard", "Onboard LED", K::Onboard, 13},
    };
    if (featureReportLength >= 162) {
        z.push_back({"jrgb2", "JRGB2 (12V analogue)", K::Analog12V, 2});
    }
    if (featureReportLength >= 185) {
        z.push_back({"jrainbow2", "JRAINBOW2 (5V addressable)", K::Addressable5V, 9});
        z.push_back({"jpipe1", "JPIPE1 (onboard)", K::Onboard, 3});
        z.push_back({"jpipe2", "JPIPE2 (onboard)", K::Onboard, 4});
    }
    return z;
}

std::vector<ZoneDef> gigabyteZones() {
    using K = HeaderKind;
    std::vector<ZoneDef> z;
    for (int i = 0; i < 8; ++i)
        z.push_back({"led" + std::to_string(i + 1),
                     "LED" + std::to_string(i + 1) + " (onboard/12V zone)",
                     K::Onboard, i});
    z.push_back({"dled1", "D_LED1 (5V addressable)", K::Addressable5V, 0x58});
    z.push_back({"dled2", "D_LED2 (5V addressable)", K::Addressable5V, 0x59});
    z.push_back({"dled3", "D_LED3 (5V addressable, IT5711)", K::Addressable5V, 0x62});
    z.push_back({"dled4", "D_LED4 (5V addressable, IT5711)", K::Addressable5V, 0x63});
    z.push_back({"onboard-argb1", "Onboard ARGB 1 (IT5711)", K::Addressable5V, 0x64});
    z.push_back({"onboard-argb2", "Onboard ARGB 2 (IT5711)", K::Addressable5V, 0x65});
    return z;
}

std::vector<ZoneDef> asrockZones() {
    using K = HeaderKind;
    return {{"rgb1", "RGB Header 1 (12V analogue)", K::Analog12V, 0},
            {"rgb2", "RGB Header 2 (12V analogue)", K::Analog12V, 1},
            {"argb1", "ARGB Header 1 (5V addressable)", K::Addressable5V, 2},
            {"argb2", "ARGB Header 2 (5V addressable)", K::Addressable5V, 3},
            {"pch", "PCH (onboard)", K::Onboard, 4},
            {"iocover", "IO cover (onboard)", K::Onboard, 5},
            {"pcb", "PCB (onboard)", K::Onboard, 6},
            {"audio", "Audio / ARGB Header 3", K::Addressable5V, 7}};
}

}  // namespace

std::vector<ZoneDef> zonesFor(const std::string& familyId, int featureReportLength) {
    if (familyId == "msi-board") return msiZones(featureReportLength);
    if (familyId == "gigabyte-board") return gigabyteZones();
    if (familyId == "asrock-board") return asrockZones();
    if (familyId == "asus-board-lighting") {
        using K = HeaderKind;
        return {{"onboard", "Onboard", K::Onboard, 0},
                {"argb-header-1", "ARGB Header 1 (5V)", K::Addressable5V, 1},
                {"argb-header-2", "ARGB Header 2 (5V)", K::Addressable5V, 2},
                {"argb-header-3", "ARGB Header 3 (5V)", K::Addressable5V, 3},
                {"rgb-12v", "RGB Header (12V analogue)", K::Analog12V, 4}};
    }
    return {};  // Colorful pending capture: no zone facts established
}

const ZoneDef* findZone(const std::vector<ZoneDef>& zones, const std::string& id) {
    for (const auto& z : zones)
        if (z.id == id) return &z;
    return nullptr;
}

// ---------------------------------------------------------------------------
// Packet builders (our own code). Field meanings are protocol facts;
// layouts below are expressed as explicit byte offsets we chose.
// ---------------------------------------------------------------------------
namespace {

// --- MSI ---
// Zone-packet generations are told apart by feature-report length:
// 112 / 162 / 185 bytes of 10-byte zone records behind report 0x52,
// last byte is the save-to-flash flag and is always 0 (volatile).
// The 761 generation takes one per-LED feature report (0x51).
struct MsiZoneSlot { const char* zoneId; int offset; int recordBytes; };

const std::vector<MsiZoneSlot>& msiSlots(int variant) {
    static const std::vector<MsiZoneSlot> s112 = {
        {"jrgb1", 1, 10}, {"jrainbow1", 11, 10}, {"jcorsair", 21, 10},
        {"jcorsair-outer", 31, 10}, {"onboard", 41, 10},
        {"onboard1", 51, 10}, {"onboard2", 61, 10}, {"onboard3", 71, 10},
        {"onboard4", 81, 10}, {"onboard5", 91, 10}, {"onboard6", 101, 10}};
    static const std::vector<MsiZoneSlot> s162 = {
        {"jrgb1", 1, 10}, {"jrainbow1", 11, 10}, {"jcorsair", 21, 10},
        {"jcorsair-outer", 31, 10}, {"onboard", 41, 10},
        {"onboard1", 51, 10}, {"onboard2", 61, 10}, {"onboard3", 71, 10},
        {"onboard4", 81, 10}, {"onboard5", 91, 10}, {"onboard6", 101, 10},
        {"onboard7", 111, 10}, {"onboard8", 121, 10}, {"onboard9", 131, 10},
        {"onboard10", 141, 10}, {"jrgb2", 151, 10}};
    static const std::vector<MsiZoneSlot> s185 = {
        {"jrgb1", 1, 10}, {"jpipe1", 11, 10}, {"jpipe2", 21, 10},
        {"jrainbow1", 31, 11}, {"jrainbow2", 42, 11}, {"jcorsair", 53, 11},
        {"jcorsair-outer", 64, 10}, {"onboard", 74, 10},
        {"onboard1", 84, 10}, {"onboard2", 94, 10}, {"onboard3", 104, 10},
        {"onboard4", 114, 10}, {"onboard5", 124, 10}, {"onboard6", 134, 10},
        {"onboard7", 144, 10}, {"onboard8", 154, 10}, {"onboard9", 164, 10},
        {"jrgb2", 174, 10}};
    static const std::vector<MsiZoneSlot> none;
    if (variant == 112) return s112;
    if (variant == 162) return s162;
    if (variant == 185) return s185;
    return none;
}

int msiVariant(int featureReportLength) {
    for (int v : {112, 162, 185, 761})
        if (featureReportLength == v || featureReportLength == v + 1) return v;
    return 0;
}

uint8_t msiModeByte(const std::string& effect, bool& ok) {
    ok = true;
    if (effect == "off") return 0;
    if (effect == "static" || effect == "direct") return 1;
    if (effect == "breathing") return 2;
    if (effect == "rainbow" || effect == "wave") return 25;
    ok = false;
    return 0;
}

bool buildMsi(int featureReportLength, const LightingRequest& req,
              std::vector<Packet>& out, std::string& error) {
    const int variant = msiVariant(featureReportLength);
    if (variant == 0) {
        error = "MSI controller variant unknown: feature-report length " +
                std::to_string(featureReportLength) +
                " is not a known generation (112/162/185/761); nothing built.";
        return false;
    }
    bool modeOk = false;
    const uint8_t mode = msiModeByte(req.effect, modeOk);
    if (!modeOk) {
        error = "MSI effect not implemented in this driver: " + req.effect;
        return false;
    }
    const int brightness = clampPct(req.brightness);
    const RgbColor colour = req.effect == "off" ? RgbColor{0, 0, 0} : req.color;

    if (variant == 761) {
        // Per-LED generation. Header byte selects the header class:
        // 0x04 addressable header, 0x06 onboard LED pipe.
        int headerClass = 0, headerNumber = 0;
        if (req.zoneId == "jargb1" || req.zoneId == "jargb2" ||
            req.zoneId == "jargb3" || req.zoneId == "jaf") {
            headerClass = 0x04;
            headerNumber = req.zoneId.back() - '0';
            if (req.zoneId == "jaf") headerNumber = 4;
        } else if (req.zoneId == "jpipe1") {
            headerClass = 0x06;
            headerNumber = 0;
        } else {
            error = "MSI 761-generation zone not implemented: " + req.zoneId;
            return false;
        }
        int leds = req.ledCount > 0 ? req.ledCount
                                     : static_cast<int>(req.frame.size());
        if (leds <= 0) {
            error = "MSI per-LED write needs an LED count or a frame; "
                    "refusing to guess the strip length.";
            return false;
        }
        leds = std::min(leds, 240);
        Packet p;
        p.featureReport = true;
        p.purpose = "msi per-led " + req.zoneId;
        p.bytes.assign(761, 0);
        p.bytes[0] = 0x51;
        p.bytes[1] = 0x09;
        p.bytes[2] = static_cast<uint8_t>(headerClass);
        p.bytes[3] = static_cast<uint8_t>(headerNumber);
        p.bytes[6] = static_cast<uint8_t>(leds);
        const auto scaled = encodeFrame(
            req.frame.empty() ? std::vector<RgbColor>(leds, colour) : req.frame,
            brightness);
        const size_t copy = std::min(scaled.size(), static_cast<size_t>(leds) * 3);
        std::memcpy(p.bytes.data() + 7, scaled.data(), copy);
        out.push_back(std::move(p));
        return true;
    }

    const auto& slots = msiSlots(variant);
    const MsiZoneSlot* slot = nullptr;
    for (const auto& s : slots)
        if (req.zoneId == s.zoneId) slot = &s;
    if (!slot) {
        error = "MSI zone " + req.zoneId + " does not exist on the " +
                std::to_string(variant) + "-byte controller generation.";
        return false;
    }
    Packet p;
    p.featureReport = true;
    p.purpose = "msi zone packet " + req.zoneId;
    if (static_cast<int>(req.currentPacket.size()) == variant) {
        p.bytes = req.currentPacket;  // preserve untouched zones
    } else {
        p.bytes.assign(variant, 0);
        // Without a read-back, untouched zones are explicitly off in
        // this packet rather than left to chance.
        for (const auto& s : slots) p.bytes[s.offset] = 0;
    }
    p.bytes[0] = 0x52;
    uint8_t* rec = p.bytes.data() + slot->offset;
    rec[0] = mode;
    rec[1] = colour.r;
    rec[2] = colour.g;
    rec[3] = colour.b;
    const int speedLevel = clampPct(req.speed) >= 67 ? 2
                           : clampPct(req.speed) >= 34 ? 1 : 0;
    const int brightLevel = (brightness * 10 + 50) / 100;  // 0..10
    rec[4] = static_cast<uint8_t>(speedLevel | (brightLevel << 2));
    rec[5] = colour.r;
    rec[6] = colour.g;
    rec[7] = colour.b;
    rec[8] = (mode == 1 || mode == 2) ? 0x80 : 0;  // custom colour flag
    rec[9] = 0;
    if (slot->recordBytes == 11)
        rec[10] = static_cast<uint8_t>(
            req.ledCount > 0 ? std::min(req.ledCount, 255) : 100);
    p.bytes[variant - 1] = 0;  // save-to-flash flag: always volatile
    out.push_back(std::move(p));
    return true;
}

// --- Gigabyte (ITE USB controllers) ---
// 64-byte packets behind report 0xCC. Hardware-effect packet, then
// an apply packet naming the zone mask. Addressable headers take
// direct per-LED chunk packets (19 LEDs per packet).
uint8_t gigabyteEffectByte(const std::string& effect, bool& ok) {
    ok = true;
    if (effect == "off") return 0;
    if (effect == "static" || effect == "direct") return 1;
    if (effect == "breathing") return 2;   // pulse
    if (effect == "rainbow") return 4;     // colour cycle
    if (effect == "wave") return 6;
    ok = false;
    return 0;
}

bool buildGigabyte(const ControllerIdentity& identity,
                   const LightingRequest& req,
                   std::vector<Packet>& out, std::string& error) {
    const auto zones = gigabyteZones();
    const ZoneDef* zone = findZone(zones, req.zoneId);
    if (!zone) {
        error = "Gigabyte zone not implemented: " + req.zoneId;
        return false;
    }
    const bool it5711 = identity.pid == 0x5711;
    const bool extendedZone = zone->wireIndex >= 0x62;
    if (extendedZone && !it5711) {
        error = "Gigabyte zone " + req.zoneId +
                " exists only on the IT5711 controller; this board's "
                "controller does not have it.";
        return false;
    }
    bool modeOk = false;
    const uint8_t effect = gigabyteEffectByte(req.effect, modeOk);
    if (!modeOk) {
        error = "Gigabyte effect not implemented in this driver: " + req.effect;
        return false;
    }
    const int brightness = clampPct(req.brightness);
    const RgbColor colour = req.effect == "off" ? RgbColor{0, 0, 0} : req.color;

    if (zone->kind == HeaderKind::Addressable5V && req.effect == "direct") {
        // Direct per-LED chunks for addressable headers.
        std::vector<RgbColor> frame = req.frame;
        if (frame.empty()) {
            if (req.ledCount <= 0) {
                error = "Gigabyte direct write needs an LED count or a frame; "
                        "refusing to guess the strip length.";
                return false;
            }
            frame.assign(std::min(req.ledCount, 1024), colour);
        }
        const auto scaled = encodeFrame(frame, brightness);
        size_t sentBytes = 0;
        while (sentBytes < scaled.size()) {
            const size_t chunkLeds =
                std::min<size_t>(19, (scaled.size() - sentBytes) / 3);
            Packet p;
            p.purpose = "gigabyte direct " + req.zoneId;
            p.bytes.assign(64, 0);
            p.bytes[0] = 0xCC;
            p.bytes[1] = static_cast<uint8_t>(zone->wireIndex);
            putU16(p.bytes, 2, static_cast<uint16_t>(sentBytes));
            p.bytes[4] = static_cast<uint8_t>(chunkLeds * 3);
            std::memcpy(p.bytes.data() + 5, scaled.data() + sentBytes,
                        chunkLeds * 3);
            out.push_back(std::move(p));
            sentBytes += chunkLeds * 3;
        }
        return true;
    }

    // Hardware-effect packet for onboard/12V zones (and static colour
    // on addressable headers through their LED index).
    int ledIndex = zone->wireIndex;
    if (zone->kind == HeaderKind::Addressable5V) {
        // Addressable headers also have an effect-zone index:
        // D_LED1=5, D_LED2=6, D_LED3=7, D_LED4=8 (board layout is
        // confirmed at physical test; label stays EXPERIMENTAL).
        ledIndex = req.zoneId == "dled1" ? 5 : req.zoneId == "dled2" ? 6
                   : req.zoneId == "dled3" ? 7 : req.zoneId == "dled4" ? 8
                   : req.zoneId == "onboard-argb1" ? 9 : 10;
    }
    Packet p;
    p.purpose = "gigabyte effect " + req.zoneId;
    p.bytes.assign(64, 0);
    p.bytes[0] = 0xCC;
    p.bytes[1] = static_cast<uint8_t>(ledIndex < 8 ? 0x20 + ledIndex
                                                   : 0x90 + (ledIndex - 8));
    putU32(p.bytes, 2, 1u << ledIndex);          // zone mask
    p.bytes[11] = effect;
    p.bytes[12] = clampByte(brightness * 255 / 100);  // max brightness
    p.bytes[13] = 0;                                   // min brightness
    p.bytes[14] = colour.b;                            // colour0, BGR order
    p.bytes[15] = colour.g;
    p.bytes[16] = colour.r;
    p.bytes[17] = 0;
    // Periods: breathing/wave timing from speed; static stays zero.
    if (effect == 2 || effect == 6 || effect == 4) {
        const int period = 1600 - clampPct(req.speed) * 12;  // 400..1600 ms
        putU16(p.bytes, 24, static_cast<uint16_t>(period));  // period1
        putU16(p.bytes, 26, 200);                            // period2
    }
    out.push_back(p);

    Packet apply;
    apply.purpose = "gigabyte apply";
    apply.bytes.assign(64, 0);
    apply.bytes[0] = 0xCC;
    apply.bytes[1] = 0x28;
    putU32(apply.bytes, 2, 1u << ledIndex);
    out.push_back(std::move(apply));
    return true;
}

// --- ASRock (USB onboard lighting controller) ---
// 65-byte output report: leading 0x00, command 0x10, zone, mode,
// colour (G,R,B by default; R,G,B on rg-swap boards), inverse speed
// byte, 0xFF marker. The commit command (0x12, save-to-flash) is
// deliberately never built by this driver.
uint8_t asrockModeByte(const std::string& effect, bool& ok) {
    ok = true;
    if (effect == "off") return 0x00;
    if (effect == "static") return 0x01;
    if (effect == "breathing") return 0x02;
    if (effect == "rainbow") return 0x0E;
    if (effect == "wave") return 0x07;
    if (effect == "direct") return 0x0F;
    ok = false;
    return 0;
}

bool buildAsrock(const LightingRequest& req, std::vector<Packet>& out,
                 std::string& error) {
    const auto zones = asrockZones();
    const ZoneDef* zone = findZone(zones, req.zoneId);
    if (!zone) {
        error = "ASRock zone not implemented: " + req.zoneId;
        return false;
    }
    bool modeOk = false;
    const uint8_t mode = asrockModeByte(req.effect, modeOk);
    if (!modeOk) {
        error = "ASRock effect not implemented in this driver: " + req.effect;
        return false;
    }
    if (req.effect == "direct") {
        // Per-LED direct stream: the controller takes one combined
        // LED stream for all zones in zone order, chunked across
        // 65-byte reports. First chunk carries 18 LEDs starting at
        // byte 9, later chunks 19 LEDs starting at byte 5; byte 64
        // is the stream marker. Zone alignment depends on the
        // board's LED-count table — EXPERIMENTAL until tested.
        std::vector<RgbColor> frame = req.frame;
        if (frame.empty()) {
            if (req.ledCount <= 0) {
                error = "ASRock direct write needs a combined LED frame or "
                        "LED count; refusing to guess the layout.";
                return false;
            }
            frame.assign(std::min(req.ledCount, 512), req.color);
        }
        std::vector<uint8_t> stream;
        stream.reserve(frame.size() * 3);
        stream = encodeFrame(frame, clampPct(req.brightness));
        // Re-order each triple to the board's colour order.
        if (!req.rgSwap)
            for (size_t i = 0; i + 2 < stream.size(); i += 3)
                std::swap(stream[i], stream[i + 1]);  // RGB -> GRB
        size_t sent = 0;
        bool first = true;
        while (sent < stream.size()) {
            const size_t offset = first ? 9 : 5;
            const size_t capacity = first ? 54 : 57;
            const size_t chunk = std::min(capacity, stream.size() - sent);
            Packet p;
            p.purpose = first ? "asrock direct initial chunk"
                              : "asrock direct chunk";
            p.bytes.assign(65, 0);
            p.bytes[1] = 0x10;
            p.bytes[3] = 0xFF;
            p.bytes[4] = first ? 0xE3 : 0xE4;
            if (first) p.bytes[7] = 0xFF;
            p.bytes[64] = 0x65;
            std::memcpy(p.bytes.data() + offset, stream.data() + sent, chunk);
            out.push_back(std::move(p));
            sent += chunk;
            first = false;
        }
        return true;
    }
    const int brightness = clampPct(req.brightness);
    RgbColor colour = req.effect == "off" ? RgbColor{0, 0, 0} : req.color;
    const auto scaled = encodeFrame({colour}, brightness);
    colour = {scaled[0], scaled[1], scaled[2]};

    Packet p;
    p.purpose = "asrock zone " + req.zoneId;
    p.bytes.assign(65, 0);
    p.bytes[0] = 0x00;
    p.bytes[1] = 0x10;
    p.bytes[3] = static_cast<uint8_t>(zone->wireIndex);
    p.bytes[4] = mode;
    if (req.rgSwap) {
        p.bytes[5] = colour.r;
        p.bytes[6] = colour.g;
    } else {
        p.bytes[5] = colour.g;
        p.bytes[6] = colour.r;
    }
    p.bytes[7] = colour.b;
    p.bytes[8] = static_cast<uint8_t>(255 - clampPct(req.speed) * 255 / 100);
    p.bytes[9] = 0xFF;
    p.bytes[16] = 0;  // single zone, not all-zone
    out.push_back(std::move(p));
    return true;
}

}  // namespace

bool buildPackets(const std::string& familyId,
                  const ControllerIdentity& identity,
                  int featureReportLength,
                  const LightingRequest& request,
                  std::vector<Packet>& out,
                  std::string& error) {
    out.clear();
    error.clear();
    const Family* family = findFamily(familyId);
    if (!family) {
        error = "Unknown motherboard family: " + familyId;
        return false;
    }
    if (!matchIdentity(familyId, identity.vid, identity.pid)) {
        error = "Controller identity does not match the " + family->vendor +
                " catalogue; nothing built.";
        return false;
    }
    if (familyId == "msi-board")
        return buildMsi(featureReportLength, request, out, error);
    if (familyId == "gigabyte-board")
        return buildGigabyte(identity, request, out, error);
    if (familyId == "asrock-board")
        return buildAsrock(request, out, error);
    if (familyId == "asus-board-lighting") {
        error = "ASUS motherboard lighting uses the verified motherboard lighting driver path, not this "
                "module's builder.";
        return false;
    }
    error = family->vendor +
            " packet template is pending capture on a real board; "
            "nothing built, nothing invented.";
    return false;
}

ApplyResult applyLighting(const std::string& familyId, uint16_t vid, uint16_t pid,
                          int featureReportLength,
                          const LightingRequest& request,
                          const ApplyOptions& options,
                          IMotherboardTransport& transport) {
    const Family* family = findFamily(familyId);
    if (!family) return {false, "Unknown motherboard family: " + familyId, 0};
    const ControllerIdentity* identity = matchIdentity(familyId, vid, pid);
    if (!identity)
        return {false,
                "Controller " + std::to_string(vid) + ":" + std::to_string(pid) +
                    " is not an exact catalogue identity for " + family->vendor +
                    "; nothing sent.",
                0};
    std::vector<Packet> packets;
    std::string error;
    const bool built = buildPackets(familyId, *identity, featureReportLength,
                                    request, packets, error);
    // Template counts as validated only when our builder produced
    // packets for this exact identity/variant/zone.
    ApplyResult gate = applyGate(*family, built, options.ownerPresentConfirmed);
    if (!gate.ok) {
        if (!built && family->packetBuilderImplemented &&
            options.ownerPresentConfirmed)
            return {false, error, 0};
        return {false, gate.reason, 0};
    }
    int sent = 0;
    for (const Packet& packet : packets) {
        std::string sendError;
        if (!transport.send(packet, sendError))
            return {false,
                    "Transport error on packet " + std::to_string(sent + 1) +
                        " (" + packet.purpose + "): " + sendError +
                        " — stopped, no retry.",
                    sent};
        ++sent;
    }
    return {true,
            gate.reason + " Sent " + std::to_string(sent) + " packet(s) to " +
                identity->model + ".",
            sent};
}

ApplyResult restoreOff(const std::string& familyId, uint16_t vid, uint16_t pid,
                       int featureReportLength, const std::string& zoneId,
                       const ApplyOptions& options,
                       IMotherboardTransport& transport) {
    LightingRequest off;
    off.zoneId = zoneId;
    off.effect = "off";
    off.color = {0, 0, 0};
    off.brightness = 0;
    // Per-LED generations need a length to blank; 240 is the packet's
    // own LED capacity, blanking beyond the strip is harmless zeros.
    off.ledCount = 240;
    return applyLighting(familyId, vid, pid, featureReportLength, off,
                         options, transport);
}

}  // namespace urgb::motherboard
