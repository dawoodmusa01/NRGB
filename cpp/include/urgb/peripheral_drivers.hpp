#pragma once
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include <string>
#include <vector>

namespace urgb {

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
// research path is KeyDominator USB capture with Dawood present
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

} // namespace urgb
