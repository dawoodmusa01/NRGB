#include "urgb/aura_driver.hpp"
#include "urgb/effects.hpp"
#include <algorithm>

namespace urgb {

const std::vector<AuraEffect>& auraEffects() {
    // Controller hardware modes. tested=false for all until Dawood
    // visually confirms each effect on his PC (light aane ke baad).
    static const std::vector<AuraEffect> effects = {
        {"off", 0x00, false, false},
        {"static", 0x01, true, false},
        {"breathing", 0x02, true, false},
        {"flashing", 0x03, true, false},
        {"spectrum-cycle", 0x04, false, false},
        {"rainbow", 0x05, false, false},
        {"spectrum-breathing", 0x06, false, false},
        {"chase-fade", 0x07, true, false},
        {"spectrum-chase-fade", 0x08, false, false},
        {"chase", 0x09, true, false},
        {"spectrum-chase", 0x0A, false, false},
        {"wave", 0x0B, false, false},
        {"chase-rainbow", 0x0C, false, false},
        {"random-flicker", 0x0D, false, false},
        {"music", 0x0E, false, false},
        {"gentle-transition", 0x10, false, false},
        {"wave-propagation", 0x11, false, false},
        {"wave-propagation-pause", 0x12, false, false},
        {"red-pulse", 0x13, false, false},
        {"direct", 0xFF, true, false},
    };
    return effects;
}

const AuraEffect* findAuraEffect(const std::string& name) {
    for (const auto& e : auraEffects())
        if (name == e.name) return &e;
    return nullptr;
}

AuraEffectCapabilities auraEffectCapabilities(const std::string& name) {
    AuraEffectCapabilities caps;
    if (name == "custom") {
        // Software gradient streamed as a direct per-LED frame;
        // not a firmware mode, so no speed byte is claimed.
        caps.known = true;
        caps.usesColor = true;
        caps.brightnessApplies = true;
        caps.speedVerified = false;
        caps.hardwareSide = false;
        caps.perHeaderColor = false;
        return caps;
    }
    const AuraEffect* effect = findAuraEffect(name);
    if (!effect) return caps;
    caps.known = true;
    caps.usesColor = effect->usesColor;
    caps.brightnessApplies = effect->usesColor;
    caps.speedVerified = false;  // no verified speed byte; never guessed
    caps.hardwareSide = name != "direct";
    caps.perHeaderColor = effect->usesColor && name != "direct";
    return caps;
}

std::vector<uint8_t> auraPacket(std::initializer_list<uint8_t> bytes) {
    // 65 se zyada bytes buffer se bahar likhte thay (UB). Ghalat size
    // par khaali packet: HID layer usay refuse kar degi.
    if (bytes.size() > 65) return {};
    std::vector<uint8_t> packet(65, 0);
    std::copy(bytes.begin(), bytes.end(), packet.begin());
    return packet;
}

RgbColor scaleBrightness(RgbColor color, int brightnessPercent) {
    int pct = std::clamp(brightnessPercent, 0, 100);
    auto scale = [pct](uint8_t c) { return (uint8_t)((c * pct + 50) / 100); };
    return {scale(color.r), scale(color.g), scale(color.b)};
}

std::vector<uint8_t> auraModePacket(int effectChannel, uint8_t mode) {
    return auraPacket({0xEC, 0x35, (uint8_t)effectChannel, 0x00, 0x00, mode});
}
std::vector<uint8_t> auraEffectColorPacket(uint16_t mask, RgbColor color) {
    std::vector<uint8_t> packet(65, 0);
    packet[0] = 0xEC; packet[1] = 0x36;
    packet[2] = (uint8_t)(mask >> 8); packet[3] = (uint8_t)(mask & 0xFF);
    packet[4] = 0x00;
    // Colour for mask bit N lives in slot N (byte 5 + N*3), so a
    // header colour never lands in another header's slot.
    for (int bit = 0; bit < 16; ++bit) {
        if (!(mask & (1u << bit))) continue;
        packet[5 + bit * 3] = color.r;
        packet[6 + bit * 3] = color.g;
        packet[7 + bit * 3] = color.b;
    }
    return packet;
}
std::vector<uint8_t> auraEffectColorPacketMulti(
    uint16_t mask, const std::vector<RgbColor>& colorsByBit) {
    std::vector<uint8_t> packet(65, 0);
    packet[0] = 0xEC; packet[1] = 0x36;
    packet[2] = (uint8_t)(mask >> 8); packet[3] = (uint8_t)(mask & 0xFF);
    packet[4] = 0x00;
    for (int bit = 0; bit < 16; ++bit) {
        if (!(mask & (1u << bit))) continue;
        if (bit >= (int)colorsByBit.size()) continue;
        packet[5 + bit * 3] = colorsByBit[bit].r;
        packet[6 + bit * 3] = colorsByBit[bit].g;
        packet[7 + bit * 3] = colorsByBit[bit].b;
    }
    return packet;
}

std::vector<std::vector<uint8_t>> auraDirectFramePackets(
    int directChannel, const std::vector<RgbColor>& frame) {
    std::vector<std::vector<uint8_t>> packets;
    if (directChannel < 0 || directChannel > 4 || frame.empty() ||
        frame.size() > 255)
        return packets;
    int ledCount = (int)frame.size();
    for (int offset = 0; offset < ledCount; offset += 20) {
        int count = std::min(20, ledCount - offset);
        bool last = offset + count >= ledCount;
        std::vector<uint8_t> packet(65, 0);
        packet[0] = 0xEC; packet[1] = 0x40;
        packet[2] = (uint8_t)(directChannel | (last ? 0x80 : 0x00));
        packet[3] = (uint8_t)(offset & 0xFF);
        packet[4] = (uint8_t)count;
        for (int i = 0; i < count; ++i) {
            packet[5 + i * 3] = frame[offset + i].r;
            packet[6 + i * 3] = frame[offset + i].g;
            packet[7 + i * 3] = frame[offset + i].b;
        }
        packets.push_back(std::move(packet));
    }
    return packets;
}

std::vector<std::vector<uint8_t>> auraDirectPackets(int directChannel,
                                                    int ledCount,
                                                    RgbColor color) {
    std::vector<std::vector<uint8_t>> packets;
    if (directChannel < 0 || directChannel > 4 || ledCount < 1 || ledCount > 255)
        return packets;
    for (int offset = 0; offset < ledCount; offset += 20) {
        int count = std::min(20, ledCount - offset);
        bool last = offset + count >= ledCount;
        std::vector<uint8_t> packet(65, 0);
        packet[0] = 0xEC; packet[1] = 0x40;
        // Apply bit is 0x80 on the final packet only (0x10 is the
        // >255 LED offset-overflow flag, unused at our counts).
        // The start LED is the separate byte 3 below.
        packet[2] = (uint8_t)(directChannel | (last ? 0x80 : 0x00));
        packet[3] = (uint8_t)(offset & 0xFF);
        packet[4] = (uint8_t)count;
        for (int i = 0; i < count; ++i) {
            packet[5 + i * 3] = color.r;
            packet[6 + i * 3] = color.g;
            packet[7 + i * 3] = color.b;
        }
        packets.push_back(std::move(packet));
    }
    return packets;
}
std::vector<RgbColor> auraCustomGradientFrame(
    const std::vector<RgbColor>& stops, int ledCount,
    int brightnessPercent) {
    std::vector<RgbColor> frame;
    if (stops.size() < 2 || stops.size() > 8 || ledCount < 1 ||
        ledCount > 255)
        return frame;
    frame.reserve((size_t)ledCount);
    for (int i = 0; i < ledCount; ++i) {
        // Position along the stop ramp: 0 at the first LED,
        // stops-1 at the last, linear between neighbouring stops.
        double pos = ledCount == 1
                         ? 0.0
                         : (double)i * (double)(stops.size() - 1) /
                               (double)(ledCount - 1);
        size_t lo = (size_t)pos;
        if (lo + 1 >= stops.size()) lo = stops.size() - 2;
        double frac = pos - (double)lo;
        auto mix = [&](uint8_t a, uint8_t b) {
            return (uint8_t)((double)a + ((double)b - (double)a) * frac +
                             0.5);
        };
        RgbColor c{mix(stops[lo].r, stops[lo + 1].r),
                   mix(stops[lo].g, stops[lo + 1].g),
                   mix(stops[lo].b, stops[lo + 1].b)};
        frame.push_back(scaleBrightness(c, brightnessPercent));
    }
    return frame;
}

std::vector<uint8_t> auraSavePacket() { return auraPacket({0xEC, 0x3F, 0x55}); }

// Gen1 select: the mainboard controller expects this once after
// opening, before effect/direct packets (public OpenRGB method).
std::vector<uint8_t> auraGen1Packet() {
    return auraPacket({0xEC, 0x52, 0x53, 0x00, 0x01});
}

bool auraAr32Firmware(const std::string& firmware) {
    return firmware.rfind("AULA3-AR32", 0) == 0;
}

static int argbIndex(const std::string& key) {
    if (key.rfind("argb", 0) != 0) return -1;
    std::string num = key.substr(4);
    if (num.empty() ||
        num.find_first_not_of("0123456789") != std::string::npos)
        return -1;
    if (num.size() > 2) return -1;  // stoi overflow se crash na ho
    int n = std::stoi(num);
    return (n >= 1 && n <= 16) ? n : -1;
}

int auraEffectChannel(const AuraProbeResult& probe, const std::string& key) {
    // Effect channels are per zone, and the numbering depends on
    // the firmware family (read from the public OpenRGB Aura
    // mainboard driver method, 2026-12-13; no code copied):
    //  - AULA3-AR32 (Dawood's B850M-E, firmware AULA3-AR32-0309):
    //    ARGB headers are channels 0,1,2,... and the onboard zone,
    //    when the board has one, comes after them.
    //  - Other firmwares: onboard zone is channel 0 when present
    //    and headers follow it; with no onboard zone headers
    //    start at 0.
    // The old per-type numbering (all headers = 1) sent every
    // header's effect mode to one wrong channel on AR32 boards.
    int i = argbIndex(key);
    if (auraAr32Firmware(probe.firmware)) {
        if (key == "onboard") return probe.argbChannels;
        return i >= 1 ? i - 1 : -1;
    }
    if (key == "onboard") return 0;
    if (i < 1) return -1;
    return probe.mainboardLeds > 0 ? i : i - 1;
}

int auraDirectChannel(const std::string& key) {
    if (key == "onboard") return 4;
    int i = argbIndex(key);
    return i >= 1 ? i - 1 : -1;
}

bool parseAuraFirmware(const std::vector<uint8_t>& response, std::string& firmware) {
    if (response.size() < 18 || response[0] != 0xEC || response[1] != 0x02) return false;
    firmware.clear();
    for (size_t i = 2; i < 18 && response[i] != 0; ++i) {
        if (response[i] < 0x20 || response[i] > 0x7E) return false;
        firmware += (char)response[i];
    }
    return !firmware.empty();
}

bool parseAuraConfigTable(const std::vector<uint8_t>& response, AuraProbeResult& out) {
    if (response.size() < 64 || response[0] != 0xEC || response[1] != 0x30) return false;
    // Purani probe values nayi parse mein na rahen: ghalat table par
    // discovered/argbChannels purane sach par khade rehte thay.
    bool wasPresent = out.present;
    std::string firmware = out.firmware;
    out = AuraProbeResult{};
    out.present = wasPresent;
    out.firmware = firmware;
    std::vector<uint8_t> table(response.begin() + 4, response.begin() + 64);
    out.configTable = table;
    // Table must carry the Aura magic, otherwise identity is unsure
    // and no lighting command may follow from this probe.
    if (table[0x00] != 0x1E || table[0x01] != 0x9F) return false;
    if (table[0x02] >= 1 && table[0x02] <= 4) {
        out.argbChannels = table[0x02];
        out.discovered = true;
    }
    // Real B850 (19AF) table: byte 0x02 = ARGB header count, byte
    // 0x03 = 12V RGB header count, byte 0x1B = board's own fixed
    // lights (0 is a real answer on boards with none, not unknown).
    // Per-header rows (6 bytes each) follow the first row, e.g.
    // 78 3C 00 01 00 00: row byte 0 = ceiling/max LEDs for that
    // header (0x78 = 120), row byte 1 = LED count currently
    // configured on the controller (0x3C = 60). Byte 0 is NOT the
    // configured count. Implausible values stay 0 (unknown); no
    // count is guessed and no resize command is derived from this.
    if (table[0x03] <= 4) out.rgbHeaders = table[0x03];
    if (table[0x1B] <= 16) out.mainboardLeds = table[0x1B];
    out.headerMaxLeds.clear();
    out.headerConfiguredLeds.clear();
    for (int i = 0; i < out.argbChannels; ++i) {
        int row = 6 + i * 6;
        int maxLeds = 0, configured = 0;
        if (row + 1 < 60) {
            if (table[row] >= 1) maxLeds = table[row];
            if (table[row + 1] >= 1 &&
                (maxLeds == 0 || table[row + 1] <= maxLeds))
                configured = table[row + 1];
        }
        out.headerMaxLeds.push_back(maxLeds);
        out.headerConfiguredLeds.push_back(configured);
    }
    return out.discovered;
}

bool AuraDriver::probe(const DeviceRecord& device, std::string& error) {
    if (device.vid == kVid && device.pid == kPid &&
        device.category == "motherboard" && device.connection == "usb-hid" &&
        mayReceiveCommands(device.status))
        return true;
    error = "not the verified ASUS AURA controller record";
    return false;
}

static bool readMarker(IHidSession& session, uint8_t marker,
                       std::vector<uint8_t>& response, std::string& error) {
    for (int i = 0; i < 5; ++i) {
        std::vector<uint8_t> report;
        std::string readError;
        if (!session.readReport(report, 1000, readError)) {
            if (!readError.empty()) { error = readError; return false; }
            return false;  // timeout
        }
        if (report.size() > 2 && report[0] == 0xEC && report[1] == marker) {
            response = std::move(report);
            return true;
        }
    }
    return false;
}

bool AuraDriver::probeHardware(AuraProbeResult& out, std::string& error,
                               const std::vector<HidDeviceInfo>* enumerated) {
    out = AuraProbeResult{};
    // Explicit re-check: duplicate suppression reset, taake Check
    // Again ke baad wahi apply user chahe to dobara bheja jaye.
    lastSentSignature_.clear();
    auto fail = [&](const std::string& e) {
        // Fail par purani topology bhi saaf: disconnect ke baad purane
        // probe par write nahi jayega.
        probe_ = AuraProbeResult{};
        cachedInfo_.reset();
        error = e;
        return false;
    };
    if (!transport_) return fail("no HID transport on this platform");
    // Candidates: exact lighting collection (FF72/00A1) pehle, phir
    // usi controller ki baqi interfaces. Enumeration kabhi usage
    // nahi de pati (open/attrs fail, sirf path se VID/PID mila) to
    // pehle controller "not detected" ho jata tha. Har candidate
    // par identity probe (firmware + config markers) lazmi hai;
    // jo interface jawab na de, us par koi lighting command nahi
    // jata, sirf agli interface aazmai jati hai.
    std::vector<HidDeviceInfo> listed;
    if (enumerated) listed = *enumerated;
    else {
        try { listed = transport_->enumerate(); } catch (...) {}
    }
    std::vector<HidDeviceInfo> candidates;
    for (const auto& d : listed)
        if (d.vid == kVid && d.pid == kPid &&
            d.usagePage == kUsagePage && d.usage == kUsage)
            candidates.push_back(d);
    for (const auto& d : listed)
        if (d.vid == kVid && d.pid == kPid &&
            !(d.usagePage == kUsagePage && d.usage == kUsage))
            candidates.push_back(d);
    if (candidates.empty()) return fail("AURA controller nahi mila");
    std::string lastError;
    for (const auto& copy : candidates) {
        std::string openError;
        auto session = transport_->open(copy, openError);
        if (!session) { lastError = openError; continue; }
        AuraProbeResult trial;
        trial.present = true;
        std::string stepError;
        if (!session->writeReport(auraPacket({0xEC, 0x82}), stepError)) {
            lastError = stepError; continue;
        }
        std::vector<uint8_t> response;
        if (!readMarker(*session, 0x02, response, stepError) ||
            !parseAuraFirmware(response, trial.firmware)) {
            lastError = stepError.empty()
                ? "motherboard controller ka jawab ajeeb hai "
                  "(firmware pehchan nahi hui); command nahi bheja jayega"
                : stepError;
            continue;
        }
        if (!session->writeReport(auraPacket({0xEC, 0xB0}), stepError)) {
            lastError = stepError; continue;
        }
        if (!readMarker(*session, 0x30, response, stepError) ||
            !parseAuraConfigTable(response, trial)) {
            lastError = stepError.empty()
                ? "motherboard controller ka jawab ajeeb hai "
                  "(config table samajh nahi aaya); command nahi bheja jayega"
                : stepError;
            continue;
        }
        out = trial;
        probe_ = out;
        cachedInfo_ = copy;  // apply ab enumeration ke baghair khulega
        return true;
    }
    // Controller mila tha lekin kisi interface ne pehchan nahi di:
    // present sach rakho, discovered false, command kabhi nahi.
    out.present = true;
    return fail(lastError.empty() ? "AURA controller nahi mila"
                                  : lastError);
}

std::vector<AuraChannel> AuraDriver::channels() const {
    std::vector<AuraChannel> out;
    std::string onboardStatus = "pata nahi chal saka";
    if (probe_.present && probe_.discovered && probe_.mainboardLeds > 0)
        onboardStatus = "laga hua hai (" + std::to_string(probe_.mainboardLeds) + " LEDs)";
    else if (!probe_.present)
        onboardStatus = "pata nahi chal saka (controller nahi mila)";
    out.push_back({"onboard", "Motherboard", "Hardware test pending", onboardStatus});
    if (probe_.discovered) {
        for (int i = 1; i <= probe_.argbChannels; ++i) {
            out.push_back({"argb" + std::to_string(i),
                           "ARGB Header " + std::to_string(i),
                           "Hardware test pending", "Connected fan or strip can't be detected"});
        }
    }
    return out;
}

std::string AuraDriver::wireSignature(const EffectSettings& settings,
                                      RgbColor scaledColor) const {
    std::string sig = settings.effect;
    sig += '|' + std::to_string(scaledColor.r) + ',' +
           std::to_string(scaledColor.g) + ',' +
           std::to_string(scaledColor.b);
    // Custom gradient: har stop (brightness-scaled) signature mein,
    // warna alag gradient wahi purana samajh kar rok diya jata.
    if (settings.effect == "custom") {
        for (const auto& stop : settings.customStops) {
            RgbColor scaled = scaleBrightness(stop, settings.brightness);
            sig += "|stop" + std::to_string(scaled.r) + ',' +
                   std::to_string(scaled.g) + ',' +
                   std::to_string(scaled.b);
        }
    }
    sig += "|topo" + std::to_string(probe_.argbChannels) + '/' +
           std::to_string(probe_.mainboardLeds);
    for (const auto& key : selected_) {
        sig += '|' + key;
        if (key != "onboard") {
            sig += ':' + std::to_string(headerLedCount(key));
            RgbColor overrideColor;
            if (headerColor(key, overrideColor))
                sig += ":ov" + std::to_string(overrideColor.r) + ',' +
                       std::to_string(overrideColor.g) + ',' +
                       std::to_string(overrideColor.b);
        }
    }
    return sig;
}

bool AuraDriver::writeSelected(const EffectSettings& settings, std::string& error,
                               bool force) {
    const bool isCustom = settings.effect == "custom";
    const AuraEffect* effect = findAuraEffect(settings.effect);
    if (!effect && !isCustom) { error = "effect '" + settings.effect + "' AURA par verified nahi"; return false; }
    // Custom stops ki jaanch sab se pehle: ghalat stops par device
    // khulta hi nahi, koi packet nahi jata.
    if (isCustom && (settings.customStops.size() < 2 ||
                     settings.customStops.size() > 8)) {
        error = "custom effect needs 2 to 8 colour stops; "
                "command nahi bheja gaya";
        return false;
    }
    if (selected_.empty()) {
        error = "koi channel select nahi hai; motherboard ko command nahi bheja gaya";
        return false;
    }
    // Adopt ki hui probe values hadood mein hon; warna mask shift
    // (1u << mainboardLeds) UB ho sakta tha.
    if (probe_.argbChannels < 0 || probe_.argbChannels > 4 ||
        probe_.mainboardLeds < 0 || probe_.mainboardLeds > 16) {
        error = "motherboard topology durust nahi; command nahi bheja gaya";
        return false;
    }
    if (selected_.count("onboard") && !probe_.discovered) {
        error = "motherboard channel detect nahi hua; command nahi bheja gaya";
        return false;
    }
    for (const auto& key : selected_) {
        if (key != "onboard" && argbIndex(key) < 1) {
            error = "channel pehchan pakki nahi ('" + key +
                    "'); motherboard ko command nahi bheja gaya";
            return false;
        }
    }
    // Validate every selected zone against the probed topology before
    // opening the device, so a bad selection sends nothing at all.
    std::vector<std::string> ordered;
    for (int i = 1; i <= probe_.argbChannels; ++i) {
        std::string key = "argb" + std::to_string(i);
        if (selected_.count(key)) ordered.push_back(key);
    }
    // A zone with no lights is skipped, never a reason to refuse
    // the zones that do have lights.
    if (selected_.count("onboard") && probe_.mainboardLeds > 0)
        ordered.push_back("onboard");
    bool onboardSkipped =
        selected_.count("onboard") && probe_.mainboardLeds == 0;
    if (ordered.empty() ||
        ordered.size() + (onboardSkipped ? 1 : 0) != selected_.size() ||
        !probe_.discovered) {
        error = "ARGB header detect nahi hua; command nahi bheja gaya";
        return false;
    }
    if (settings.effect == "direct" && selected_.count("onboard") &&
        probe_.mainboardLeds < 1) {
        error = "motherboard par fixed LEDs detect nahi hue; command nahi bheja gaya";
        return false;
    }
    // Sirf onboard select ho, fixed LEDs hon hi na, aur effect rang
    // wala ho: ye pehle EC35 bhej kar phir error deta tha. Ab
    // validation packet se pehle hai, kuch nahi jata.
    if (!isCustom && effect->usesColor && settings.effect != "direct" &&
        selected_.size() == 1 && selected_.count("onboard") &&
        probe_.mainboardLeds == 0) {
        error = "motherboard par fixed LEDs detect nahi hue; command nahi bheja gaya";
        return false;
    }
    if (!transport_) { error = "no HID transport on this platform"; return false; }
    RgbColor color = scaleBrightness(settings.color, settings.brightness);
    // Duplicate write band: bilkul wahi wire halat dobara bhejna
    // HID traffic ke siwa kuch nahi. Validation upar ho chuki hai,
    // is liye ghalat selection yahan success nahi banti. Restore
    // force=true se aata hai: deselect par packet lazmi jata hai.
    std::string signature = wireSignature(settings, color);
    if (!force && !lastSentSignature_.empty() &&
        signature == lastSentSignature_) {
        ++suppressedApplies_;
        return true;
    }
    // Probe wala device path cache se; cache na ho to ek dafa
    // enumerate karke yaad kar lo. Open fail par cache saaf aur
    // error wapas — usi call mein retry kabhi nahi.
    if (!cachedInfo_) {
        const HidDeviceInfo* info =
            transport_->findUsage(kVid, kPid, kUsagePage, kUsage);
        if (!info) { error = "AURA controller nahi mila"; return false; }
        cachedInfo_ = *info;
    }
    auto session = transport_->open(*cachedInfo_, error);
    if (!session) {
        cachedInfo_.reset();
        lastSentSignature_.clear();
        return false;
    }
    // Har packet ginati ke saath; koi bhi fail signature saaf kar
    // deta hai taake agli koshish aadhi halat par bharosa na kare.
    // Our sessions are short-lived (open per apply), so the Gen1
    // select the reference driver sends once per device open goes
    // at the start of every session, before any mode packet.
    if (!session->writeReport(auraGen1Packet(), error)) {
        lastSentSignature_.clear();
        return false;
    }
    ++sentPackets_;
    auto writeCounted = [&](const std::vector<uint8_t>& packet) {
        if (!session->writeReport(packet, error)) {
            lastSentSignature_.clear();
            return false;
        }
        ++sentPackets_;
        return true;
    };
    // Only selected channels are written; unselected headers untouched.
    // Firmware effects (static included), following the public
    // OpenRGB Aura mainboard method: per selected zone, EC35 mode
    // on that zone's own effect channel, then EC36 colour with
    // the zone's mask bits -- always, colourless modes included
    // (their colour bytes are zero). EC36 slots are global: the
    // onboard zone occupies the first mainboardLeds slots, header
    // i sits at slot mainboardLeds + (i-1). EC3F 0x55 is never
    // sent here: it preserves state in board memory across
    // power-off (flash wear), it is not an apply/commit step --
    // saveToBoard() is the explicit API for it. Brightness is
    // applied by scaling the colour; speed/direction have no
    // verified byte on this controller and are not sent. Direct
    // streaming is separate: EC35 0xFF, then EC40 per-LED frames
    // at the user resize count.
    bool direct = settings.effect == "direct" || isCustom;
    if (direct) {
        for (const auto& key : ordered)
            if (!writeCounted(auraModePacket(
                    auraEffectChannel(probe_, key), 0xFF)))
                return false;
        for (const auto& key : ordered) {
            int leds = key == "onboard" ? probe_.mainboardLeds
                                        : headerLedCount(key);
            if (leds < 1) {
                error = "channel par LED count detect nahi hua; command nahi bheja gaya";
                return false;
            }
            // Custom: per-LED gradient frame (brightness stops par
            // scale hoti hai). Direct: solid colour frame.
            std::vector<std::vector<uint8_t>> packets =
                isCustom
                    ? auraDirectFramePackets(
                          auraDirectChannel(key),
                          auraCustomGradientFrame(settings.customStops,
                                                  leds,
                                                  settings.brightness))
                    : auraDirectPackets(auraDirectChannel(key), leds,
                                        color);
            if (packets.empty()) {
                error = "direct frame nahi bana; command nahi bheja gaya";
                lastSentSignature_.clear();
                return false;
            }
            for (const auto& packet : packets)
                if (!writeCounted(packet)) return false;
        }
        lastSentSignature_ = signature;
        return true;
    }
    RgbColor effectColor = effect->usesColor ? color : RgbColor{0, 0, 0};
    for (const auto& key : ordered) {
        if (!writeCounted(auraModePacket(auraEffectChannel(probe_, key),
                                         effect->mode)))
            return false;
        if (key == "onboard") {
            if (probe_.mainboardLeds > 0) {
                uint16_t mask =
                    (uint16_t)((1u << probe_.mainboardLeds) - 1u);
                if (!writeCounted(
                        auraEffectColorPacket(mask, effectColor)))
                    return false;
            }
        } else {
            int i = argbIndex(key);
            int bit = probe_.mainboardLeds + (i - 1);
            if (bit < 16) {
                RgbColor zoneColor = effectColor;
                RgbColor overrideColor;
                if (effect->usesColor && headerColor(key, overrideColor))
                    zoneColor = overrideColor;
                std::vector<RgbColor> byBit(16, zoneColor);
                if (!writeCounted(auraEffectColorPacketMulti(
                        (uint16_t)(1u << bit), byBit)))
                    return false;
            }
        }
    }
    lastSentSignature_ = signature;
    return true;
}

bool AuraDriver::apply(const DeviceRecord& device, const EffectSettings& settings,
                       std::string& error) {
    if (!probe(device, error)) return false;
    EffectSettings checked = settings;
    // Record ke verified effects khaali hon to driver khud fehrist
    // nahi banata: supported claim sirf record se aata hai.
    if (!validateSettings(device, checked, error)) return false;
    return writeSelected(checked, error);
}

bool AuraDriver::setHeaderLedCount(const std::string& key, int count) {
    int i = argbIndex(key);
    if (i < 1 || i > probe_.argbChannels) return false;
    int ceiling = (i - 1 < (int)probe_.headerMaxLeds.size() &&
                   probe_.headerMaxLeds[i - 1] > 0)
                      ? probe_.headerMaxLeds[i - 1] : kArgbDirectLeds;
    if (count < 1 || count > ceiling) return false;
    if ((int)headerLedCounts_.size() < probe_.argbChannels)
        headerLedCounts_.resize(probe_.argbChannels, 0);
    if (headerLedCounts_[i - 1] != count) lastSentSignature_.clear();
    headerLedCounts_[i - 1] = count;
    return true;
}

int AuraDriver::headerLedCount(const std::string& key) const {
    int i = argbIndex(key);
    if (i < 1) return 0;
    // User resize setting wins; before any resize, mirror the count
    // configured on the controller, then the header ceiling.
    if (i - 1 < (int)headerLedCounts_.size() && headerLedCounts_[i - 1] > 0)
        return headerLedCounts_[i - 1];
    if (i - 1 < (int)probe_.headerConfiguredLeds.size() &&
        probe_.headerConfiguredLeds[i - 1] > 0)
        return probe_.headerConfiguredLeds[i - 1];
    if (i - 1 < (int)probe_.headerMaxLeds.size() &&
        probe_.headerMaxLeds[i - 1] > 0)
        return probe_.headerMaxLeds[i - 1];
    return kArgbDirectLeds;
}

bool AuraDriver::setHeaderColor(const std::string& key, RgbColor color,
                                int brightnessPercent) {
    int i = argbIndex(key);
    if (i < 1 || i > probe_.argbChannels) return false;
    if ((int)headerColors_.size() < probe_.argbChannels) {
        headerColors_.resize(probe_.argbChannels, RgbColor{});
        headerColorSet_.resize(probe_.argbChannels, false);
    }
    headerColors_[i - 1] = scaleBrightness(color, brightnessPercent);
    headerColorSet_[i - 1] = true;
    lastSentSignature_.clear();
    return true;
}

void AuraDriver::clearHeaderColor(const std::string& key) {
    int i = argbIndex(key);
    if (i >= 1 && i - 1 < (int)headerColorSet_.size() &&
        headerColorSet_[i - 1]) {
        headerColorSet_[i - 1] = false;
        lastSentSignature_.clear();
    }
}

bool AuraDriver::headerColor(const std::string& key, RgbColor& out) const {
    int i = argbIndex(key);
    if (i < 1 || i - 1 >= (int)headerColorSet_.size() ||
        !headerColorSet_[i - 1])
        return false;
    out = headerColors_[i - 1];
    return true;
}

bool AuraDriver::restore(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    // Back to Aura default rainbow, sirf selected channels par:
    // unselected header/onboard ki roshni (vendor ki ho sakti hai)
    // restore ke naam par overwrite nahi hogi. EC35 per channel
    // type only -- rainbow is colourless, so no EC36, and restore
    // never sends the EC3F board-memory save.
    if (selected_.empty()) {
        error = "koi channel select nahi hai; restore write nahi bheja gaya";
        return false;
    }
    EffectSettings rainbow;
    rainbow.effect = "rainbow";
    // Restore hamesha asal packet bhejta hai, duplicate
    // suppression is par nahi lagti.
    return writeSelected(rainbow, error, /*force=*/true);
}

bool AuraDriver::saveToBoard(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    if (!probe_.discovered) {
        error = "Motherboard controller was not identified; nothing was saved";
        return false;
    }
    if (!transport_) { error = "no HID transport on this platform"; return false; }
    if (!cachedInfo_) {
        const HidDeviceInfo* info =
            transport_->findUsage(kVid, kPid, kUsagePage, kUsage);
        if (!info) { error = "AURA controller nahi mila"; return false; }
        cachedInfo_ = *info;
    }
    auto session = transport_->open(*cachedInfo_, error);
    if (!session) {
        cachedInfo_.reset();
        return false;
    }
    if (!session->writeReport(auraGen1Packet(), error)) return false;
    ++sentPackets_;
    // The one and only EC3F 0x55 sender: explicit save to board
    // memory so the current state survives power-off.
    if (!session->writeReport(auraSavePacket(), error)) return false;
    ++sentPackets_;
    return true;
}

} // namespace urgb
