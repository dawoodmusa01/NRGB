#pragma once
#include "urgb/types.hpp"

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace urgb {

// ---------------------------------------------------------------------------
// Software streaming renderer + colour math (v1.1.0).
//
// Why this exists (owner-verified audit, 2026-12-13): the EC35 mode
// packet carries no brightness and no speed byte, and multi-colour
// firmware modes ignore the EC36 colour slot. The v1.0.1 workaround
// rendered dimmed multi-colour effects as ONE static direct frame, so
// Rainbow/Spectrum stopped moving, every multi-colour effect looked
// identical, and the speed slider did nothing. The fix is a real
// software renderer: animated effects are rendered here and streamed
// as EC40 direct frames by BoardLightingDriver's worker thread,
// paced adaptively toward 60 fps (FramePacer below): the old fixed
// 20 fps stepped rainbow hue by 3.4 degrees per frame at speed 50
// (9 degrees at speed 100), which read as choppy motion.
// Firmware modes are still used where they are the honest best path:
// static, off, restore, music (no audio input exists to stream from),
// and colour-animated effects (breathing/chase/flashing) at identity
// settings (speed 50, saturation 100, illumination 50), where the
// controller's own animation is hardware-verified. Any deviation in
// speed/saturation/illumination streams instead, so every slider the
// UI shows reaches the wire. Nothing here copies third-party code;
// the renderers are original, built on the EC40 direct-frame packet
// shape this driver already used for custom gradients.
// ---------------------------------------------------------------------------

struct HsvColor {
    double h = 0.0;  // degrees, 0..360
    double s = 0.0;  // 0..1
    double v = 0.0;  // 0..1
};
struct HslColor {
    double h = 0.0;  // degrees, 0..360
    double s = 0.0;  // 0..1
    double l = 0.0;  // 0..1
};

HsvColor rgbToHsv(RgbColor color);
RgbColor hsvToRgb(HsvColor color);
HslColor rgbToHsl(RgbColor color);
RgbColor hslToRgb(HslColor color);

// Saturation/illumination sliders were removed at the owner's
// request; Brightness is the only intensity control. This stays as
// an identity so old payloads/profiles carrying the fields are
// ignored (never an error) and colours go out exactly as picked.
RgbColor adjustSaturationIllumination(RgbColor color, int saturation,
                                      int illumination);

// Advanced Colour Engine: one OKLCH pipeline for preview and
// hardware. Hue rotates, Saturation scales OKLCH vendor peripheral lighting (50 =
// neutral, 0 = grey, 100 = double vendor peripheral lighting, gamut-clipped safely),
// Lightness offsets perceptual OKLCH L (50 = neutral, soft limits
// keep the colour recognisable, never the old white/black wash),
// then manual calibration gains + gamma. Brightness stays a
// separate output scale applied by the caller.
struct OklchColor { double l = 0, c = 0, h = 0; };
OklchColor rgbToOklch(RgbColor color);
RgbColor oklchToRgb(OklchColor color);
RgbColor applyColourEngine(RgbColor color, const EffectSettings& settings);
bool colourEngineIsNeutral(const EffectSettings& settings);

// Conservative per-channel gain for the streamed renderer only.
// Addressable LEDs render green/blue hot compared with red, which is
// why a picked purple could look blue-violet on the fans. The gains
// are deliberately small (green 0.96, blue 0.94, red untouched) and
// are NOT applied to the firmware EC36 colour path, whose colours
// are hardware-verified exactly as sent. NOT hardware-verified yet:
// the owner Apply test decides whether these stay.
RgbColor applyRendererGain(RgbColor color);

// Calibrated swatch palette. The frontend SWATCHES list must carry
// exactly these values (both sides have a test pinning the list), so
// the colour the user taps is the colour the backend renders.
// Purple is a real purple (#A020F0, hue ~276) instead of the old
// electric violet #8B00FF that read blue on the fans; yellow/blue/
// green/cyan are nudged for LED appearance; red stays pure red.
struct CalibratedSwatch {
    const char* name;
    const char* hex;
    RgbColor color;
};
const std::vector<CalibratedSwatch>& calibratedSwatches();

// Gradient interpolation in HSV along the shortest hue path, so a
// red->blue gradient passes through magenta instead of grey-brown
// RGB lerp. position is 0..1 across the stops (stops evenly spaced,
// first stop at 0, last at 1; wrap=true treats the ramp as a cycle
// back to the first stop for scrolling gradients).
RgbColor gradientColourAt(const std::vector<RgbColor>& stops,
                          double position, bool wrap);

// Speed slider (0..100) to phase rate in cycles per second. Gentle
// curve: 0 is a slow drift (never frozen, never fake), 50 is about
// one cycle per 5 seconds, 100 is one cycle per 2 seconds.
double speedPhaseRate(int speed);

// True when this effect is rendered by the streaming worker for the
// given settings. Multi-colour animated effects always stream (their
// firmware modes cannot take brightness/speed/saturation at all);
// colour-animated effects stream on any speed/saturation/illumination
// deviation from identity and use firmware otherwise; custom-rainbow
// and multi-colour are software-only and always stream; static, off,
// direct, custom (static gradient) and music never stream.
bool effectStreams(const EffectSettings& settings);
// True when the effect animates at all (speed slider is meaningful).
bool effectIsAnimated(const std::string& effect);
// True when the effect's output uses the picked colour / gradient.
bool effectUsesColour(const std::string& effect);
// True for the software gradient effects (custom-rainbow, multi-colour).
bool effectUsesGradient(const std::string& effect);
// True for animated effects that exist only in the software renderer
// (comet, gradient, color-cycle): no firmware mode, always streamed.
// Every layer that validates an effect name (backend protocol,
// driver, capabilities) must accept these alongside the firmware
// modes and gradient effects, or the effect is advertised but
// unreachable.
bool isSoftwareAnimatedEffect(const std::string& effect);

// One streamed channel: everything the renderer needs, snapshotted at
// apply time so the worker never reads driver state that can change
// under it.
struct StreamChannel {
    std::string key;          // "argb1", "onboard", ...
    int effectChannel = -1;   // EC35 channel for the 0xFF select
    int directChannel = -1;   // EC40 channel
    int ledCount = 0;
    RgbColor colour{255, 255, 255};  // raw picked colour (pre-adjust)
    bool hasColourOverride = false;
    RgbColor colourOverride{255, 255, 255};  // raw per-header colour
    int overrideBrightness = 100;  // per-header brightness when set
};

// Render one frame for one channel at the given phase (in cycles,
// fractional; computed from elapsed time by the worker so a late
// frame skips ahead instead of replaying stale frames -- latest
// frame wins). Brightness, saturation and illumination from the
// settings are applied here; identity is saturation 100,
// illumination 50, brightness 100. Rainbow is tiled per fan
// (12-LED period) so the whole spectrum is visible on every fan
// instead of one 60-LED gradient slice. Empty when ledCount is out
// of range or the effect has no renderer.
std::vector<RgbColor> renderStreamFrame(const EffectSettings& settings,
                                        const StreamChannel& channel,
                                        double phaseCycles);
// Zero-allocation hot path: renders into a caller-owned buffer whose
// capacity is reused frame after frame (cleared, never shrunk).
// Identical output to renderStreamFrame; empty on invalid input.
void renderStreamFrameInto(const EffectSettings& settings,
                           const StreamChannel& channel,
                           double phaseCycles,
                           std::vector<RgbColor>& out);

// ---------------------------------------------------------------------------
// Adaptive frame pacing for the streaming worker.
//
// Target is 60 fps, but a frame is several HID packet writes and
// their cost is only known by measuring it: if writes take 20 ms,
// demanding a frame every 16.7 ms cannot be met and the old fixed
// 50 ms schedule simply collapsed to the write time with a large
// phase jump per frame. This pacer measures each frame's
// render+write duration (exponential moving average), stretches
// the interval to fit it with headroom, and never asks for more
// than the old 20 fps floor interval when writes are slow -- so a
// slow controller gets a steady, evenly spaced frame rate instead
// of bursts, and a fast one gets smooth 60 fps. Deadlines stay
// anchored to the schedule (no drift accumulation); a frame that
// overruns its deadline re-anchors to finish + a small idle gap
// instead of firing the next frame immediately back-to-back.
// Pure arithmetic on millisecond timestamps: unit-testable without
// hardware or real time.
// ---------------------------------------------------------------------------
class FramePacer {
public:
    static constexpr double kTargetIntervalMs = 1000.0 / 60.0;
    static constexpr double kMaxIntervalMs = 50.0;  // old 20 fps floor
    static constexpr double kMinGapMs = 2.0;

    // Current frame interval: target, stretched to fit the
    // measured write cost, capped at the old fixed interval.
    double intervalMs() const;
    // Given the deadline this frame was scheduled for and its
    // actual start/finish timestamps (ms, any monotonic epoch),
    // record the frame cost and return the next deadline.
    double nextDeadlineMs(double scheduledMs, double frameStartMs,
                          double frameFinishMs);

private:
    double writeEmaMs_ = 0.0;
    bool haveSample_ = false;
};

// ---------------------------------------------------------------------------
// Command queue for the backend protocol loop.
//
// The Electron shell serialises its own requests, but the backend must
// never execute two hardware commands at once, never silently drop an
// important command (off / restore / detect / release), and must be
// able to coalesce a burst of apply requests to the latest one
// instead of replaying every stale slider position on the hardware.
// This queue is the single ordering point: FIFO execution, dedupe of
// identical queued requests, coalescing marks for superseded applies,
// cancellation by id/kind, and a wait-timeout for non-important
// commands (important commands never expire and are never evicted).
// Pure logic with an injectable clock so it is unit-testable without
// hardware or real time.
// ---------------------------------------------------------------------------
struct QueuedCommand {
    uint64_t id = 0;
    std::string kind;        // protocol cmd, e.g. "apply"
    std::string payload;     // raw request line (executor re-parses)
    std::string dedupeKey;   // identical queued key = duplicate
    bool important = false;  // never dropped, never expires
    bool coalescible = false;  // a newer same-kind command supersedes
    int64_t enqueuedMs = 0;
    std::shared_ptr<std::atomic<bool>> cancelled =
        std::make_shared<std::atomic<bool>>(false);
};

enum class QueuePushResult {
    Accepted,
    Deduped,        // identical request already queued; not added
    ReplacedOldest, // full: oldest non-important evicted for important
    Full,           // refused; caller must answer with an error
};

// A queued request line larger than this is refused (Full) instead
// of being stored: legitimate protocol requests are a few hundred
// bytes, and an unbounded line would let a stuck or hostile client
// grow backend memory without limit. The caller answers the refusal
// in FIFO order, so no response is ever silently dropped.
inline constexpr size_t kMaxQueuedPayloadBytes = 64 * 1024;

class CommandQueue {
public:
    // Capacity counts live (non-cancelled) commands; cancelled
    // entries awaiting their FIFO answer do not block new work, but
    // total storage is hard-bounded at twice the capacity. A
    // capacity of 0 is clamped to 1: a queue that can hold nothing
    // would silently refuse even important commands. Not internally
    // synchronised: callers serialise access (the backend protocol
    // loop holds its queue mutex around every call).
    explicit CommandQueue(size_t capacity = 32)
        : capacity_(capacity == 0 ? 1 : capacity) {}

    QueuePushResult push(QueuedCommand command);
    // Next command to execute (FIFO), or nullopt when empty. Cancelled
    // commands are returned too (flag set) so the executor can answer
    // them in order instead of leaving the client waiting.
    std::optional<QueuedCommand> pop();
    std::optional<QueuedCommand> peek() const;
    size_t size() const { return queue_.size(); }
    bool empty() const { return queue_.empty(); }
    size_t capacity() const { return capacity_; }

    // True when a newer coalescible command of the same kind is queued
    // behind the given id: the older one is superseded and must not
    // touch hardware (latest frame/settings win).
    bool hasNewerCoalescible(const std::string& kind, uint64_t id) const;
    // Cancel by id or by kind; returns how many were marked. Important
    // commands are never cancelled by kind (off/restore must run).
    int cancel(uint64_t id);
    int cancelKind(const std::string& kind);
    // Non-important commands that waited longer than timeoutMs are
    // expired: removed and returned so the executor can answer them
    // with a timeout error in order. Important commands never expire.
    std::vector<QueuedCommand> takeExpired(int64_t nowMs,
                                           int64_t timeoutMs);

private:
    size_t capacity_;
    std::deque<QueuedCommand> queue_;
};

}  // namespace urgb
