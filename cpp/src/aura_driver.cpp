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
    };
    return effects;
}

const AuraEffect* findAuraEffect(const std::string& name) {
    for (const auto& e : auraEffects())
        if (name == e.name) return &e;
    return nullptr;
}

std::vector<uint8_t> auraPacket(std::initializer_list<uint8_t> bytes) {
    std::vector<uint8_t> packet(65, 0);
    std::copy(bytes.begin(), bytes.end(), packet.begin());
    return packet;
}

RgbColor scaleBrightness(RgbColor color, int brightnessPercent) {
    int pct = std::clamp(brightnessPercent, 0, 100);
    auto scale = [pct](uint8_t c) { return (uint8_t)((c * pct + 50) / 100); };
    return {scale(color.r), scale(color.g), scale(color.b)};
}

std::vector<uint8_t> auraArgbPacket(int channelIndex, uint8_t mode, RgbColor color) {
    return auraPacket({0xEC, 0x3B, (uint8_t)channelIndex, 0x00, mode,
                       color.r, color.g, color.b});
}
std::vector<uint8_t> auraOnboardModePacket(uint8_t mode) {
    return auraPacket({0xEC, 0x35, 0x04, 0x00, 0x00, mode});
}
std::vector<uint8_t> auraOnboardColorPacket(int ledCount, RgbColor color) {
    std::vector<uint8_t> packet(65, 0);
    int leds = std::clamp(ledCount, 1, 16);
    uint16_t mask = (uint16_t)((1u << leds) - 1u);
    packet[0] = 0xEC; packet[1] = 0x36;
    packet[2] = (uint8_t)(mask >> 8); packet[3] = (uint8_t)(mask & 0xFF);
    packet[4] = 0x00;
    for (int i = 0; i < leds; ++i) {
        packet[5 + i * 3] = color.r;
        packet[6 + i * 3] = color.g;
        packet[7 + i * 3] = color.b;
    }
    return packet;
}
std::vector<uint8_t> auraApplyPacket() { return auraPacket({0xEC, 0x3F, 0x55}); }

bool parseAuraFirmware(const std::vector<uint8_t>& response, std::string& firmware) {
    if (response.size() < 18 || response[0] != 0xEC || response[1] != 0x02) return false;
    firmware.clear();
    for (size_t i = 2; i < 18 && response[i] != 0; ++i) firmware += (char)response[i];
    return !firmware.empty();
}

bool parseAuraConfigTable(const std::vector<uint8_t>& response, AuraProbeResult& out) {
    if (response.size() < 64 || response[0] != 0xEC || response[1] != 0x30) return false;
    std::vector<uint8_t> table(response.begin() + 4, response.begin() + 64);
    out.configTable = table;
    if (table[0x02] >= 1 && table[0x02] <= 4) {
        out.argbChannels = table[0x02];
        out.discovered = true;
    }
    // table[0x1C] held mainboard LED count on the verified test board;
    // na mile to 0 (detect nahi hua), andaza kabhi nahi.
    if (table[0x1C] >= 1 && table[0x1C] <= 16) out.mainboardLeds = table[0x1C];
    return out.discovered;
}

bool AuraDriver::probe(const DeviceRecord& device, std::string& error) {
    if (device.vid == kVid && device.pid == kPid &&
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

bool AuraDriver::probeHardware(AuraProbeResult& out, std::string& error) {
    out = AuraProbeResult{};
    if (!transport_) { error = "no HID transport on this platform"; return false; }
    const HidDeviceInfo* info = transport_->find(kVid, kPid, kUsagePage);
    if (!info) { error = "AURA controller nahi mila"; return false; }
    HidDeviceInfo copy = *info;
    auto session = transport_->open(copy, error);
    if (!session) return false;
    out.present = true;
    // Pehchan pakki hona lazmi hai: firmware aur config table dono ka
    // jawab sahi marker ke saath aaye, warna ajeeb jawab/timeout par
    // probe fail aur motherboard ko koi command nahi jayegi.
    if (!session->writeReport(auraPacket({0xEC, 0x82}), error)) return false;
    std::vector<uint8_t> response;
    if (!readMarker(*session, 0x02, response, error) ||
        !parseAuraFirmware(response, out.firmware)) {
        if (error.empty())
            error = "motherboard controller ka jawab ajeeb hai "
                    "(firmware pehchan nahi hui); command nahi bheja jayega";
        return false;
    }
    if (!session->writeReport(auraPacket({0xEC, 0xB0}), error)) return false;
    if (!readMarker(*session, 0x30, response, error) ||
        !parseAuraConfigTable(response, out)) {
        if (error.empty())
            error = "motherboard controller ka jawab ajeeb hai "
                    "(config table samajh nahi aaya); command nahi bheja jayega";
        return false;
    }
    probe_ = out;
    return true;
}

std::vector<AuraChannel> AuraDriver::channels() const {
    std::vector<AuraChannel> out;
    std::string onboardStatus = "pata nahi chal saka";
    if (probe_.present && probe_.discovered && probe_.mainboardLeds > 0)
        onboardStatus = "laga hua hai (" + std::to_string(probe_.mainboardLeds) + " LEDs)";
    else if (!probe_.present)
        onboardStatus = "pata nahi chal saka (controller nahi mila)";
    // UI naam generic hai (Dawood ki hidayat): sirf "Motherboard".
    out.push_back({"onboard", "Motherboard", "Hardware test pending", onboardStatus});
    // Headers utne hi jitne asal mein detect hue. Detect na hon to ek bhi
    // header UI mein nahi aayega; fixed 3 kabhi nahi dikhenge.
    if (probe_.discovered) {
        for (int i = 1; i <= probe_.argbChannels; ++i) {
            // Header occupancy cannot be detected electrically; say so.
            out.push_back({"argb" + std::to_string(i),
                           "ARGB Header " + std::to_string(i),
                           "Hardware test pending", "Connected fan or strip can't be detected"});
        }
    }
    return out;
}

bool AuraDriver::writeSelected(const EffectSettings& settings, std::string& error) {
    const AuraEffect* effect = findAuraEffect(settings.effect);
    if (!effect) { error = "effect '" + settings.effect + "' AURA par verified nahi"; return false; }
    // Koi channel select hi nahi to motherboard ko khaali command bhi
    // nahi jayegi.
    if (selected_.empty()) {
        error = "koi channel select nahi hai; motherboard ko command nahi bheja gaya";
        return false;
    }
    // Onboard rang ke liye LED ginati pakki maloom hona lazmi hai;
    // andaza laga kar packet kabhi nahi jayega.
    if (selected_.count("onboard") && effect->usesColor &&
        probe_.mainboardLeds <= 0) {
        error = "motherboard LED ginati detect nahi hui; command nahi bheja gaya";
        return false;
    }
    for (const auto& key : selected_) {
        if (key != "onboard" && key.rfind("argb", 0) != 0) {
            error = "channel pehchan pakki nahi ('" + key +
                    "'); motherboard ko command nahi bheja gaya";
            return false;
        }
        if (key.rfind("argb", 0) == 0) {
            std::string num = key.substr(4);
            if (num.empty() ||
                num.find_first_not_of("0123456789") != std::string::npos) {
                error = "ARGB header pehchan pakki nahi ('" + key +
                        "'); motherboard ko command nahi bheja gaya";
                return false;
            }
        }
    }
    if (!transport_) { error = "no HID transport on this platform"; return false; }
    const HidDeviceInfo* info = transport_->find(kVid, kPid, kUsagePage);
    if (!info) { error = "AURA controller nahi mila"; return false; }
    HidDeviceInfo copy = *info;
    auto session = transport_->open(copy, error);
    if (!session) return false;
    RgbColor color = scaleBrightness(settings.color, settings.brightness);
    // Only selected channels are written; unselected headers untouched.
    for (const auto& key : selected_) {
        if (key.rfind("argb", 0) == 0) {
            int index = std::stoi(key.substr(4)) - 1;
            if (!probe_.discovered || index < 0 || index >= probe_.argbChannels) {
                error = "ARGB header detect nahi hua; command nahi bheja gaya";
                return false;
            }
            if (!session->writeReport(auraArgbPacket(index, effect->mode, color), error))
                return false;
        }
    }
    if (selected_.count("onboard")) {
        if (!session->writeReport(auraOnboardModePacket(effect->mode), error)) return false;
        if (effect->usesColor &&
            !session->writeReport(auraOnboardColorPacket(probe_.mainboardLeds, color), error))
            return false;
    }
    return session->writeReport(auraApplyPacket(), error);
}

bool AuraDriver::apply(const DeviceRecord& device, const EffectSettings& settings,
                       std::string& error) {
    if (!probe(device, error)) return false;
    EffectSettings checked = settings;
    DeviceRecord record = device;
    if (record.effects.empty())
        for (const auto& e : auraEffects()) record.effects.push_back(e.name);
    if (!validateSettings(record, checked, error)) return false;
    return writeSelected(checked, error);
}

bool AuraDriver::restore(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    // Back to Aura default rainbow on onboard + all ARGB headers.
    auto saved = selected_;
    selected_.clear();
    selected_.insert("onboard");
    if (probe_.discovered)
        for (int i = 1; i <= probe_.argbChannels; ++i)
            selected_.insert("argb" + std::to_string(i));
    EffectSettings rainbow;
    rainbow.effect = "rainbow";
    bool ok = writeSelected(rainbow, error);
    selected_ = saved;
    return ok;
}

} // namespace urgb
