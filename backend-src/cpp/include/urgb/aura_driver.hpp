#pragma once
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include "urgb/streaming.hpp"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace urgb {

// ASUS AURA LED Controller (USB HID 0B05:19AF, usage page 0xFF72,
// usage 0x00A1), motherboard onboard RGB + multiple 5V ARGB headers as
// separate channels. This is a fresh implementation from published
// protocol facts (no third-party code copied): 65-byte EC reports,
// EC35 effect/direct mode select, EC36 effect colour, EC3F 0x55
// save-to-board-memory, EC40 direct per-LED frames in 20-LED chunks
// with apply bit 0x80 on the last packet of a channel; the
// start-LED offset is its own byte (packet byte 3). Effect mode is
// selected per zone (AR32 firmware: ARGB headers are channels
// 0,1,2,... and onboard follows them; other firmwares: onboard is
// channel 0 when present). Which header an effect colour belongs to
// is chosen by the EC36 mask bit (slot = mainboardLeds + header-1).
// Direct channels are per header: Header i = i-1 and onboard = 4.
// Static is a firmware effect (mode 0x01 + EC36 colour), never a
// direct frame. EC3F 0x55 preserves the current state in board
// memory across power-off; it is NOT an apply/commit step, and
// sending it on every apply would wear the board flash, so ordinary
// apply/restore never send it -- only the explicit saveToBoard()
// API does, and never while streaming.
//
// Brightness/speed/saturation/illumination (v1.1.0): the EC35 mode
// packet carries no brightness or speed byte (bytes 3-4 are zero)
// and multi-colour firmware modes ignore the EC36 colour slot, so
// none of those controls can reach a firmware multi-colour mode
// (owner-verified bug, 2026-12-13). Animated effects are therefore
// rendered in software (streaming.hpp) and streamed as EC40 direct
// frames at ~20 fps by a worker thread: HID session opened once,
// Gen1 select once, EC35 0xFF once per channel, then EC40 frames
// only -- never EC36/EC3F while streaming. Phase comes from elapsed
// time, so a late frame skips ahead (latest frame wins, no stale
// replay). Firmware modes remain for static, off, restore, music
// (no audio input to stream from; brightness/speed do not apply to
// it and capabilities say so), and colour-animated effects
// (breathing/chase/flashing) at identity settings (speed 50,
// saturation 100, illumination 50), where the controller animation
// is hardware-verified on the owner's TUF B850M-E WIFI; any
// deviation streams instead so every slider reaches the wire.
// Streaming stops on off/static/firmware apply, restore, detect,
// ownership release, sleep, EOF, conflict and halt; a HID error
// while streaming stops the worker immediately with no retry and is
// reported through the stream-error callback so the safety layer
// can halt control. The first streamed frame is written
// synchronously by apply(), so a successful apply always means at
// least one real frame reached the controller.
//
// Honest limits:
// - The controller reports how many ARGB headers exist, not whether a
//   fan/strip is plugged into a header. Occupancy is NOT detectable
//   electrically (ARGB data line is one-way), so detect notes say
//   "detect nahi ho saka" instead of guessing.
// - Static and breathing are hardware-verified on the owner's
//   TUF B850M-E WIFI (both ARGB headers); the streamed renderers are
//   NOT hardware-verified yet -- the owner Apply test decides.

struct AuraEffect {
    const char* name;
    uint8_t mode;
    bool usesColor;
    bool tested;  // true only after visual confirmation on real hardware
};
const std::vector<AuraEffect>& auraEffects();
const AuraEffect* findAuraEffect(const std::string& name);

// Per-mode capability metadata for the UI, so controls that cannot
// work are never shown as if they could. speedVerified means the
// speed slider really changes what the hardware shows (streamed
// effects, and colour-animated effects which stream on deviation);
// it is false for static/off/direct/custom/music, where no speed
// byte exists and none is invented. hardwareSide means the effect
// runs on the controller at identity settings with no streaming.
struct AuraEffectCapabilities {
    bool known = false;
    bool usesColor = false;
    bool usesGradient = false;
    bool brightnessApplies = false;
    bool speedVerified = false;
    bool saturationApplies = false;
    bool illuminationApplies = false;
    bool streamed = false;
    bool hardwareSide = false;
    bool perHeaderColor = false;
};
AuraEffectCapabilities auraEffectCapabilities(const std::string& name);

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
    int argbChannels = 0;         // config table byte 0x02; 0 = unknown
    int mainboardLeds = 0;        // config table byte 0x1B; 0 = none counted
    int rgbHeaders = 0;           // config table byte 0x03 (12V, detected-only)
    // Per-ARGB-header rows in the config table (6 bytes each, first
    // row at table offset 6): row byte 0 is the header ceiling/max
    // (0x78 = 120 on the B850 board), row byte 1 is the LED count
    // currently configured on the controller (0x3C = 60 there).
    // Firmware-effect length comes from that controller config; the
    // user's resize setting (saved in the app) only changes direct
    // frame length, because no verified packet exists to push a new
    // count to the controller for firmware effects. 0 = unknown /
    // implausible row value, never a guessed count.
    std::vector<int> headerMaxLeds;         // row byte 0: ceiling
    std::vector<int> headerConfiguredLeds;  // row byte 1: configured
    std::vector<uint8_t> configTable;  // raw, kept for later inspection
};

// Pure packet builders (65-byte reports, report ID 0xEC). Unit-testable
// without hardware; they prove packet shape, never compatibility.
std::vector<uint8_t> auraPacket(std::initializer_list<uint8_t> bytes);
// EC35: select a firmware effect (or 0xFF direct) on an effect channel.
std::vector<uint8_t> auraModePacket(int effectChannel, uint8_t mode);
// EC36: effect colour with a 16-bit light mask; colours start at byte 5.
std::vector<uint8_t> auraEffectColorPacket(uint16_t mask, RgbColor color);
// EC36 with a different colour per mask bit (per-header colours):
// colorsByBit[i] is used only when mask bit i is set, stored in slot i
// (byte 5 + i*3). Bits beyond the vector size stay zero. The firmware
// effect itself is shared per channel type; only the colour is
// per-header, which is exactly what the mask slots allow.
std::vector<uint8_t> auraEffectColorPacketMulti(
    uint16_t mask, const std::vector<RgbColor>& colorsByBit);
// EC40: one solid-colour direct frame, chunked at 20 LEDs per packet.
// Byte 2 = direct channel | apply bit 0x80 on the final packet only;
// byte 3 = start LED, byte 4 = LED count in this packet. Empty when
// inputs are invalid.
std::vector<std::vector<uint8_t>> auraDirectPackets(int directChannel,
                                                    int ledCount,
                                                    RgbColor color);
// EC40 per-LED frame: one colour per LED (gradient/custom frames),
// chunked at 20 LEDs per packet, apply bit 0x80 on the final packet
// only. Empty when the channel is invalid or the frame is empty or
// longer than 500 LEDs. Pure builder; sending stays with the driver.
std::vector<std::vector<uint8_t>> auraDirectFramePackets(
    int directChannel, const std::vector<RgbColor>& frame);
// Custom gradient frame: 2..8 colour stops interpolated evenly
// across ledCount LEDs (first LED = first stop, last LED = last
// stop) in HSV along the shortest hue path, with saturation /
// illumination / brightness applied. Empty when the stops or LED
// count are out of range. Pure builder; the driver sends it through
// auraDirectFramePackets in direct mode.
std::vector<RgbColor> auraCustomGradientFrame(
    const std::vector<RgbColor>& stops, int ledCount,
    int brightnessPercent, int saturation = 100,
    int illumination = 50);
// Rainbow frame at phase 0: the full spectrum tiled per fan
// (12-LED period) so every fan shows every colour, scaled by
// brightnessPercent. This is one frame of the streamed rainbow
// renderer, kept as a pure builder for tests. Empty when ledCount
// is out of range.
std::vector<RgbColor> auraRainbowFrame(int ledCount,
                                       int brightnessPercent);
// EC3F 55: save current state to board memory. Explicit save only.
std::vector<uint8_t> auraSavePacket();
bool auraAr32Firmware(const std::string& firmware);
// Channel numbering for a zone key ("onboard", "argb1", ...); -1 invalid.
int auraEffectChannel(const AuraProbeResult& probe, const std::string& key);
int auraDirectChannel(const std::string& key);
RgbColor scaleBrightness(RgbColor color, int brightnessPercent);
bool parseAuraFirmware(const std::vector<uint8_t>& response, std::string& firmware);
bool parseAuraConfigTable(const std::vector<uint8_t>& response, AuraProbeResult& out);

class AuraDriver : public IDriver {
public:
    static constexpr uint16_t kVid = 0x0B05;
    static constexpr uint16_t kPid = 0x19AF;
    static constexpr uint16_t kUsagePage = 0xFF72;
    static constexpr uint16_t kUsage = 0x00A1;  // 19AF lighting collection
    static constexpr int kArgbDirectLeds = 120; // per-header frame length

    explicit AuraDriver(std::shared_ptr<IHidTransport> transport)
        : transport_(std::move(transport)) {}
    ~AuraDriver() { stopStreaming(); }
    AuraDriver(const AuraDriver&) = delete;
    AuraDriver& operator=(const AuraDriver&) = delete;

    std::string name() const override { return "asus-aura"; }
    // Accepts only the verified AURA record; never unknown hardware.
    bool probe(const DeviceRecord& device, std::string& error) override;
    bool apply(const DeviceRecord& device, const EffectSettings& settings,
               std::string& error) override;
    bool restore(const DeviceRecord& device, std::string& error) override;
    // Explicit user action only: EC3F 0x55, preserve the current
    // lighting state in board memory across power-off. Ordinary
    // apply/restore never send this (flash wear).
    bool saveToBoard(const DeviceRecord& device, std::string& error);

    // Read-only hardware probe (firmware + config table). Safe: no writes
    // to lighting state, only the two documented query reports.
    // enumerated diya jaye to wahi list istemal hoti hai (ek check
    // pass mein machine ek hi dafa enumerate hoti hai); na diya
    // jaye to driver khud enumerate karta hai. Probe explicit
    // re-check hai, is liye duplicate-write suppression bhi reset
    // ho jati hai: Check Again ke baad wahi apply dobara bheja
    // ja sakta hai.
    bool probeHardware(AuraProbeResult& out, std::string& error,
                       const std::vector<HidDeviceInfo>* enumerated = nullptr);
    const AuraProbeResult& lastProbe() const { return probe_; }
    // Probe result adopt karo (probeHardware ke baad, ya unit test mein).
    void adoptProbeResult(AuraProbeResult probe) {
        stopStreaming();
        probe_ = std::move(probe);
        cachedInfo_.reset();
        lastSentSignature_.clear();
    }
    // Measured HID traffic (benchmark/tests): kitne packets asal
    // mein gaye, aur kitne identical apply baghair packet bheje
    // rokay gaye. Dawa nahi, ginati hai.
    uint64_t sentPacketCount() const { return sentPackets_.load(); }
    uint64_t suppressedApplyCount() const { return suppressedApplies_; }
    std::vector<AuraChannel> channels() const;

    // Resize: user-set LED count per ARGB header (the board cannot
    // read strip length), saved as an app setting. 1..header ceiling
    // (headerMaxLeds). Direct/streaming frames use this count;
    // firmware effects keep the controller-configured length
    // (headerConfiguredLeds) -- no verified resize packet exists, so
    // none is invented. Before any resize, headerLedCount() mirrors
    // the configured count, falling back to the ceiling.
    bool setHeaderLedCount(const std::string& key, int count);
    int headerLedCount(const std::string& key) const;

    // Per-header colour: each ARGB header may carry its own colour
    // (and brightness) for colour-supporting firmware effects, sent
    // in that header's EC36 mask slot. Headers without an override
    // use the apply-wide colour. The effect stays shared per channel
    // type; a different effect per header is not something this
    // controller offers, so it is never claimed. Clearing an
    // override returns the header to the shared colour.
    bool setHeaderColor(const std::string& key, RgbColor color,
                        int brightnessPercent);
    void clearHeaderColor(const std::string& key);
    bool headerColor(const std::string& key, RgbColor& out) const;

    // Channel selection: only selected channels are ever written.
    // Selection badle to duplicate suppression reset: naye channel
    // ko wahi effect bhi asal packet se jayega.
    void setSelectedChannels(std::set<std::string> keys) {
        if (keys != selected_) lastSentSignature_.clear();
        selected_ = std::move(keys);
    }
    const std::set<std::string>& selectedChannels() const { return selected_; }

    // --- software streaming (v1.1.0) ---
    // Stop the worker and join it. Safe to call when not streaming,
    // from any thread except the worker itself. Does not send any
    // lighting command: the last streamed frame stays lit until the
    // next apply/restore/off replaces it.
    void stopStreaming();
    bool streaming() const { return streaming_.load(); }
    uint64_t streamGeneration() const { return streamGeneration_.load(); }
    std::string streamingEffect() const;
    // Last streaming HID error (empty when none). The worker stops
    // itself on error with no retry; the owner of the safety layer
    // must halt control when this is set (backend does so on the
    // next protocol request, and the callback fires immediately).
    std::string streamError() const;
    void clearStreamError();
    void setStreamErrorCallback(
        std::function<void(const std::string&)> callback) {
        std::lock_guard<std::mutex> lock(streamStateMutex_);
        streamErrorCallback_ = std::move(callback);
    }

private:
    bool writeSelected(const EffectSettings& settings, std::string& error,
                       bool force = false, bool firmwareOnly = false);
    // Streaming internals. writeMutex_ serialises every hardware
    // write path (apply/restore/probe/save/stream start) so two
    // sessions can never write at once; the worker itself only
    // writes EC40 frames on its own session and never takes
    // writeMutex_ (stop joins it while holding the mutex).
    bool startStreamingLocked(const EffectSettings& settings,
                              const std::vector<StreamChannel>& channels,
                              const std::string& signature,
                              std::string& error);
    void stopStreamingLocked();
    void streamWorker(std::unique_ptr<IHidSession> session,
                      EffectSettings settings,
                      std::vector<StreamChannel> channels,
                      uint64_t generation);
    void recordStreamError(const std::string& error);
    // Aakhri kamyab apply ka wire signature. Bilkul wahi apply
    // dobara aaye to koi packet nahi jata (duplicate write band);
    // rang/effect/selection/LED-count/probe kuch bhi badle, ya
    // restore/Check Again ho, to signature saaf aur packet jata
    // hai. Fail honay par bhi saaf: aadha write halat mashkook hai.
    std::string wireSignature(const EffectSettings& settings,
                              RgbColor scaledColor) const;
    std::shared_ptr<IHidTransport> transport_;
    // Probe par mila device path yaad rehta hai: har apply par
    // poori HID enumeration (har interface open) fazool thi.
    // Open fail ho to cache saaf, lekin usi call mein retry nahi
    // (motherboard safety: error par auto-stop, retry kabhi nahi).
    std::optional<HidDeviceInfo> cachedInfo_;
    std::string lastSentSignature_;
    std::atomic<uint64_t> sentPackets_{0};
    std::mutex writeMutex_;
    // Streaming state. streaming_/streamGeneration_ are atomic for
    // lock-free reads; the rest is guarded by streamStateMutex_
    // (worker touches it only to record an error / clear streaming).
    std::thread streamThread_;
    std::atomic<bool> streaming_{false};
    std::atomic<bool> streamStop_{false};
    std::atomic<uint64_t> streamGeneration_{0};
    mutable std::mutex streamStateMutex_;
    std::condition_variable streamWake_;
    std::string streamingEffect_;
    std::string streamError_;
    std::function<void(const std::string&)> streamErrorCallback_;
    uint64_t suppressedApplies_ = 0;
    AuraProbeResult probe_;
    // Nothing selected by default: a phantom "onboard" default
    // would target a zone that may not exist (0 onboard LEDs).
    std::set<std::string> selected_;
    std::vector<int> headerLedCounts_;  // resize values, per header
    // Per-header colour overrides, stored raw with their own
    // brightness so firmware and streamed paths each apply
    // saturation/illumination/brightness exactly once.
    // headerColorSet_[i] says whether header i+1 has one.
    std::vector<RgbColor> headerColors_;
    std::vector<int> headerColorBrightness_;
    std::vector<bool> headerColorSet_;
};

} // namespace urgb
