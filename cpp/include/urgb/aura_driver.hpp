#pragma once
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include <set>
#include <string>
#include <vector>

namespace urgb {

// ASUS AURA LED Controller (USB HID 0B05:19AF, usage page 0xFF72),
// motherboard onboard RGB + multiple 5V ARGB headers as separate
// channels. Protocol knowledge comes from the verified Python prototype
// (firmware AULA3-AR32-0309 probe); this C++ driver is a fresh
// implementation. Hardware effects only: writes happen on Apply, there
// is no polling and no software streaming.
//
// Honest limits:
// - The controller reports how many ARGB headers exist, not whether a
//   fan/strip is plugged into a header. Occupancy is NOT detectable
//   electrically (ARGB data line is one-way), so detect notes say
//   "detect nahi ho saka" instead of guessing.
// - Visual colour test on Dawood's PC is still pending (power outage),
//   so the record stays PARTIALLY SUPPORTED and effects are "test baaki"
//   until Dawood confirms each one on real hardware.

struct AuraEffect {
    const char* name;
    uint8_t mode;
    bool usesColor;
    bool tested;  // true only after visual confirmation on real hardware
};
const std::vector<AuraEffect>& auraEffects();
const AuraEffect* findAuraEffect(const std::string& name);

struct AuraChannel {
    std::string key;    // "onboard", "argb1", ...
    std::string label;
    std::string note;   // "test baaki" until visually confirmed
    std::string detectStatus;
};

struct AuraProbeResult {
    bool present = false;
    bool discovered = false;      // config table parsed successfully
    std::string firmware;
    int argbChannels = 0;         // 0 = detect nahi hua; fixed ginati kabhi nahi
    int mainboardLeds = 0;        // 0 = detect nahi hua
    std::vector<uint8_t> configTable;  // raw, kept for later inspection
};

// Pure packet builders (65-byte reports, report ID 0xEC). Unit-testable
// without hardware; they prove packet shape, never compatibility.
std::vector<uint8_t> auraPacket(std::initializer_list<uint8_t> bytes);
std::vector<uint8_t> auraArgbPacket(int channelIndex, uint8_t mode, RgbColor color);
std::vector<uint8_t> auraOnboardModePacket(uint8_t mode);
std::vector<uint8_t> auraOnboardColorPacket(int ledCount, RgbColor color);
std::vector<uint8_t> auraApplyPacket();
RgbColor scaleBrightness(RgbColor color, int brightnessPercent);
bool parseAuraFirmware(const std::vector<uint8_t>& response, std::string& firmware);
bool parseAuraConfigTable(const std::vector<uint8_t>& response, AuraProbeResult& out);

class AuraDriver : public IDriver {
public:
    static constexpr uint16_t kVid = 0x0B05;
    static constexpr uint16_t kPid = 0x19AF;
    static constexpr uint16_t kUsagePage = 0xFF72;

    explicit AuraDriver(std::shared_ptr<IHidTransport> transport)
        : transport_(std::move(transport)) {}

    std::string name() const override { return "asus-aura"; }
    // Accepts only the verified AURA record; never unknown hardware.
    bool probe(const DeviceRecord& device, std::string& error) override;
    bool apply(const DeviceRecord& device, const EffectSettings& settings,
               std::string& error) override;
    bool restore(const DeviceRecord& device, std::string& error) override;

    // Read-only hardware probe (firmware + config table). Safe: no writes
    // to lighting state, only the two documented query reports.
    bool probeHardware(AuraProbeResult& out, std::string& error);
    const AuraProbeResult& lastProbe() const { return probe_; }
    // Probe result adopt karo (probeHardware ke baad, ya unit test mein).
    void adoptProbeResult(AuraProbeResult probe) { probe_ = std::move(probe); }
    std::vector<AuraChannel> channels() const;

    // Channel selection: only selected channels are ever written.
    void setSelectedChannels(std::set<std::string> keys) { selected_ = std::move(keys); }
    const std::set<std::string>& selectedChannels() const { return selected_; }

private:
    bool writeSelected(const EffectSettings& settings, std::string& error);
    std::shared_ptr<IHidTransport> transport_;
    AuraProbeResult probe_;
    std::set<std::string> selected_{"onboard"};
};

} // namespace urgb
