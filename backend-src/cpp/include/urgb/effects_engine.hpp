#pragma once
#include "urgb/types.hpp"
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace urgb {

// Stage 4 — Effects Engine.
// Pure frame generator: diye gaye time + LED count par per-LED RGB frame.
// Hardware ko kuch nahi likhta; driver frame ko apne protocol mein badalta
// hai. Jahan device ka apna (hardware-side) effect maujood ho wahan wohi
// preferred hai (CPU halka, streaming nahi) — descriptor ka
// hardwarePreferred flag yehi batata hai; software frame tab use hota hai
// jab hardware effect na ho ya per-LED control chahiye ho.
// CPU halka: frame buffer engine ke paas rehta hai aur reuse hota hai;
// LED count na badle to per-frame allocation nahi hoti.

enum class EffectKind {
    Static, Rainbow, Breathing, Wave, ColorCycle, Gradient, Flash, Strobe,
    Pulse, Meteor, Reactive, Temperature, Music, Custom, Off
};

struct EffectDescriptor {
    EffectKind kind;
    const char* name;            // catalogue naam, effects.hpp se milta julta
    bool hardwarePreferred;      // device-side effect ho to wohi use karo
    bool needsStreaming;         // software frame har tick bhejna padega
    bool usesColorSequence;
    const char* description;
};
const std::vector<EffectDescriptor>& effectDescriptors();  // 14 effects + off
const EffectDescriptor* findEffectDescriptor(const std::string& name);
bool effectKindFromName(const std::string& name, EffectKind& out);
const char* toString(EffectKind kind);

enum class EffectDirection { Forward, Reverse, Alternate };
bool directionFromString(const std::string& text, EffectDirection& out);
const char* toString(EffectDirection d);

// Ek zone = frame ke andar LEDs ka hissa. Zones diye jayein to sirf unhi
// LEDs par roshni aati hai, baaki kaale; har zone ko apna phase offset
// milta hai taake channels alag-alag bhi chal saken. offset/count frame
// ke andar clamp hote hain, bahar wala hissa ignore hota hai.
struct ZoneSpan {
    int offset = 0;
    int count = 0;               // <=0 = offset se aakhir tak
    bool enabled = true;
    double phaseOffset = 0.0;    // cycles mein (0..1 = ek poora cycle)
};

// Custom effect ka ek keyframe: loop ke andar is waqt par ye rang,
// agle keyframe tak smooth interpolate hota hai.
struct Keyframe {
    int64_t timeMs = 0;          // loop ke andar ka waqt
    RgbColor color{};
    int brightness = 100;        // 0..100
};

struct EffectParams {
    EffectKind kind = EffectKind::Static;
    std::vector<RgbColor> colors{{255, 255, 255}};  // color sequence
    int brightness = 100;        // 0..100
    int speed = 50;              // 0..100 (0 = taqreeban ruka hua)
    EffectDirection direction = EffectDirection::Forward;
    std::vector<ZoneSpan> zones; // khaali = poora frame ek zone
    // Temperature effect
    double temperatureC = 40.0;
    double tempMinC = 30.0;      // is par thanda (neela) rang
    double tempMaxC = 90.0;      // is par garam (laal) rang
    // Music effect: level 0..1 (audio capture is module ke bahar hai)
    double musicLevel = 0.0;
    // Reactive effect
    RgbColor reactiveBase{16, 16, 16};
    int reactiveDecayMs = 600;   // trigger ke baad roshni ghulti hai
    // Custom effect
    std::vector<Keyframe> keyframes;
    int64_t customLoopMs = 4000; // <=0 = aakhri keyframe ka waqt
};

// --- Rang ke helpers (parse/format/convert) ---
// "#RRGGBB", "RRGGBB", "#RGB", "0xRRGGBB" sab chalte hain.
bool parseHexColorExt(const std::string& text, RgbColor& out);
std::string formatHexColor(RgbColor c, bool withHash = true);  // "#RRGGBB"
// "255, 128, 0" ya "rgb(255,128,0)"; 0..255 se bahar refuse.
bool parseRgbColor(const std::string& text, RgbColor& out);
std::string formatRgbColor(RgbColor c);                        // "rgb(r,g,b)"
// HEX ya RGB dono pehchanta hai (UI input ke liye).
bool parseColor(const std::string& text, RgbColor& out);

RgbColor hsvToRgb(double hDeg, double s, double v);  // h 0..360, s/v 0..1
RgbColor lerpColor(RgbColor a, RgbColor b, double t);
RgbColor scaleColor(RgbColor c, double factor);      // factor clamp 0..1
// Temperature -> rang: neela -> cyan -> hara -> peela -> laal.
// Range se bahar clamp, kabhi guess nahi ke sensor sahi hai.
RgbColor temperatureColor(double tempC, double minC, double maxC);

class EffectsEngine {
public:
    // Frame banao. Wapas milne wala span engine ke buffer ka hai aur
    // agle render tak valid hai; caller copy kar le agar rakhna ho.
    // ledCount <= 0 par khaali frame. Waqt peeche jaye to bhi frame
    // deterministic rehta hai (reactive decay ke siwa).
    std::span<const RgbColor> render(const EffectParams& params, int ledCount,
                                     int64_t timeMs);
    // Apne buffer mein likho (allocation bilkul caller ke paas).
    void renderInto(const EffectParams& params, std::span<RgbColor> out,
                    int64_t timeMs);
    const std::vector<RgbColor>& frame() const { return buffer_; }
    size_t bufferCapacity() const { return buffer_.capacity(); }

    // Reactive trigger: ledIndex < 0 = saari LEDs. Waqt render wala hi
    // clock use karo. Trigger ke baad roshni decay hoti hai.
    void reactiveTrigger(int ledIndex, int64_t timeMs);
    void clearReactive();
    // Music level smoothing: achanak uchhaal naram, girna dheere.
    // Raw level do, smoothed wapas milta hai; params mein wohi dalo.
    double smoothMusicLevel(double rawLevel, int64_t timeMs);

private:
    std::vector<RgbColor> buffer_;
    std::vector<int64_t> reactiveAt_;  // per-LED aakhri trigger waqt, -1 = kabhi nahi
    int64_t reactiveAllAt_ = -1;       // saari LEDs wala aakhri trigger
    double musicSmoothed_ = 0.0;
    int64_t musicLastMs_ = -1;
};

} // namespace urgb
