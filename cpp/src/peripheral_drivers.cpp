#include "urgb/peripheral_drivers.hpp"

namespace urgb {

bool parseMouseConfig(const std::vector<uint8_t>& config, MouseConfigInfo& out) {
    // Layout verified by prototype config read: effect at 53,
    // brightness byte at 56, color R/G/B at 57/59/58 (note G/B order).
    if (config.size() < 60) return false;
    out.effect = config[53];
    out.brightnessByte = config[56];
    out.color = {config[57], config[59], config[58]};
    out.parsed = true;
    return true;
}

bool GloriousMouseDriver::probe(const DeviceRecord& device, std::string& error) {
    if (device.vid == kVid && device.pid == kPid) return true;
    error = "not the verified Mouse record";
    return false;
}

bool GloriousMouseDriver::present() {
    return transport_ && transport_->find(kVid, kPid) != nullptr;
}

bool GloriousMouseDriver::readConfig(MouseConfigInfo& out, std::string& error) {
    if (!transport_) { error = "no HID transport on this platform"; return false; }
    const HidDeviceInfo* ctrl = nullptr;
    const HidDeviceInfo* data = nullptr;
    auto devices = transport_->enumerate();
    for (const auto& d : devices) {
        if (d.vid != kVid || d.pid != kPid) continue;
        if (d.featureReportLength >= 520) data = &d;
        else if (d.featureReportLength >= 6) ctrl = &d;
    }
    if (!ctrl || !data) { error = "Mouse nahi mila"; return false; }
    HidDeviceInfo ctrlCopy = *ctrl, dataCopy = *data;
    auto ctrlSession = transport_->open(ctrlCopy, error);
    if (!ctrlSession) return false;
    auto dataSession = transport_->open(dataCopy, error);
    if (!dataSession) return false;
    if (!ctrlSession->setFeature({0x05, 0x11, 0, 0, 0, 0}, error)) return false;
    std::vector<uint8_t> config;
    if (!dataSession->getFeature(0x04, 520, config, error)) return false;
    if (!parseMouseConfig(config, out)) { error = "mouse config samajh nahi aaya"; return false; }
    return true;
}

bool GloriousMouseDriver::apply(const DeviceRecord& device, const EffectSettings&,
                                std::string& error) {
    if (!probe(device, error)) return false;
    // Writing writes the mouse EEPROM. Disabled until a careful test
    // with Dawood present and a config backup taken first.
    error = "mouse likhna abhi band hai (test baaki, EEPROM ehtiyaat)";
    return false;
}

bool GloriousMouseDriver::restore(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    error = "mouse restore supported nahi; lighting waisi hi chhodi gayi";
    return false;
}

bool BloodyKeyboardDriver::probe(const DeviceRecord& device, std::string& error) {
    if (device.vid == kVid && device.pid == kPid) return true;
    error = "not the Bloody MS68 record";
    return false;
}

bool BloodyKeyboardDriver::present() {
    return transport_ && transport_->find(kVid, kPid) != nullptr;
}

bool BloodyKeyboardDriver::apply(const DeviceRecord& device, const EffectSettings&,
                                 std::string& error) {
    if (!probe(device, error)) return false;
    error = "Keyboard abhi support nahi (protocol undocumented, capture research baaki)";
    return false;
}

bool BloodyKeyboardDriver::restore(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    error = "Keyboard abhi support nahi; keyboard apne Fn effects par hai";
    return false;
}

} // namespace urgb
