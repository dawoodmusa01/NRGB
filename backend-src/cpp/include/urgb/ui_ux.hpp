#pragma once
#include "urgb/config.hpp"    // Profile, DeviceProfileEntry
#include "urgb/profiles.hpp"  // validateProfileName / validateProfileStrict
#include "urgb/types.hpp"     // RgbColor, EffectSettings, DeviceRecord, status
#include <string>
#include <vector>

namespace urgb {

// UI/UX core helpers (pure model logic, koi hardware write nahi).
//
// Ye module sirf faislay aur summaries banata hai jo Win32/Qt UI dikha
// sakti hai: colour text parse/format, presets, per-device/group apply
// PLAN (asal write caller ka verified raasta hi karega), profile preview,
// duplicate naam, delete confirmation policy, Compatibility Center
// summary, DPI scaling, keyboard shortcuts aur performance helpers.
//
// Safety usool yahan bhi wohi hain jo baaki core ke hain:
// - RAM (category "ram" / connection "smbus") kabhi plan/summary mein nahi.
// - Deselected, not-detected, DETECTED ONLY / UNSUPPORTED / UNKNOWN /
//   CONFLICT channel kabhi apply plan mein nahi aata.
// - Delete shortcut seedha delete kabhi nahi karta; hamesha confirmation.
// - Generic display naam hi bahar jata hai, model naam kabhi nahi.

// --- Colour text ---------------------------------------------------------

bool colorsEqual(const RgbColor& a, const RgbColor& b);

// "#RGB" / "#RRGGBB" (shuru/aakhir ki spaces aur baghair '#' bhi chalega).
// #RGB har digit double hota hai (#F80 -> FF8800). Alpha wali lambai
// (#RGBA / #RRGGBBAA), ghalat characters aur khaali text reject hain;
// reject par `out` nahi badalta.
bool parseHexColorInput(const std::string& text, RgbColor& out);

// "r,g,b" ya "rgb(r, g, b)" (spaces aur RGB/Rgb case chalega).
// Har value 0..255 ki poori integer honi chahiye: 256, -1, 1.5, khaali
// hissa, extra hissa aur rgba(...) sab reject hain; `out` nahi badalta.
bool parseRgbColorInput(const std::string& text, RgbColor& out);

// Dono shaklein: '#' se shuru ho to HEX, warna RGB text.
bool parseColorInput(const std::string& text, RgbColor& out);

std::string formatHexColor(const RgbColor& color);  // "#RRGGBB"
std::string formatRgbColor(const RgbColor& color);  // "rgb(r, g, b)"

// --- Colour presets --------------------------------------------------------

struct ColorPreset {
    std::string name;
    RgbColor color{};
};

// Tay-shuda presets: naam aur colour dono unique hain (test se verified).
const std::vector<ColorPreset>& colorPresets();

// --- Per-device / group apply plan -----------------------------------------

struct ApplyChannel {
    std::string deviceId;
    std::string channelKey;  // "onboard", "argb1", "main", ...
    std::string category;    // motherboard, argb-header, mouse, ram...
    std::string connection;  // usb-hid, smbus, header...
    CompatibilityStatus status = CompatibilityStatus::UnknownHardware;
    bool detected = false;   // asal mein detect hua hai
    bool selected = false;   // user ka tick ON hai
};

enum class ApplyTargetKind {
    SingleChannel,     // ek channel (deviceId + channelKey)
    Device,            // ek device ke saaray selected channels
    HeadersGroup,      // saaray selected ARGB header channels
    MotherboardGroup,  // motherboard category ke selected channels
    AllSelected        // har selected eligible channel
};

struct ApplyTarget {
    ApplyTargetKind kind = ApplyTargetKind::AllSelected;
    std::string deviceId;    // SingleChannel / Device ke liye
    std::string channelKey;  // SingleChannel ke liye
};

struct ApplyPlanEntry {
    std::string deviceId;
    std::string channelKey;
    std::string category;
};

struct ApplyPlanSkip {
    std::string deviceId;
    std::string channelKey;
    std::string reason;  // deselected / RAM / unsupported / duplicate...
};

struct ApplyPlan {
    std::vector<ApplyPlanEntry> entries;  // sirf yehi write ke qabil hain
    std::vector<ApplyPlanSkip> skipped;   // wajah ke saath, chhupaya nahi
    std::vector<std::string> errors;      // settings ghalat hon to entries khaali
    EffectSettings settings;
    bool ok() const { return errors.empty(); }
    bool empty() const { return entries.empty(); }
};

// Plan banana khud koi command nahi bhejta. Har target ke liye sirf woh
// channels aate hain jo detected + selected + mayReceiveCommands hon;
// RAM, deselected, unsupported/detected-only/unknown/conflict aur
// duplicate (deviceId+channelKey dobara) hamesha skip hote hain, wajah
// ke saath. Settings invalid hon (unknown effect, brightness/speed
// range se bahar, unknown direction) to errors bhartay hain aur ek bhi
// entry nahi banti.
ApplyPlan buildApplyPlan(const std::vector<ApplyChannel>& channels,
                         const std::vector<ApplyTarget>& targets,
                         const EffectSettings& settings);

// Aam raasta: saaray selected eligible channels.
ApplyPlan buildSelectedApplyPlan(const std::vector<ApplyChannel>& channels,
                                 const EffectSettings& settings);

// --- Profile preview ---------------------------------------------------------

struct ProfilePreview {
    std::string name;
    int deviceCount = 0;
    int selectedCount = 0;
    std::vector<std::string> selectedDeviceIds;  // naam ke hisaab se sorted
    std::vector<std::string> effects;            // unique, pehli tarteeb mein
    std::vector<std::string> validationErrors;   // saari ghaltiyan ek saath
    bool valid() const { return validationErrors.empty(); }
    // Ek line ki saaf summary UI ke liye, masalan:
    // "Gaming — 3 devices, 2 selected, effects: static, rainbow"
    std::string summaryText() const;
};

ProfilePreview buildProfilePreview(const Profile& profile);

// --- Duplicate naam suggestion ---------------------------------------------

// "Name copy", phir "Name copy 2", "Name copy 3"... Maujooda naamon se
// takrao kabhi nahi (case-insensitive, Windows file naam ki tarah) aur
// nateeja profile naam ki 64-character hadd ke andar rehta hai. Naam
// pehle se "Name copy" / "Name copy 2" ho to agla number aata hai,
// "copy copy" kabhi nahi banta.
std::string suggestDuplicateProfileName(
    const std::string& name, const std::vector<std::string>& existingNames);

// --- Delete confirmation policy ----------------------------------------------

struct ProfileDeletePolicy {
    bool allowed = false;              // asal delete abhi ho sakta hai
    bool blocked = false;              // confirm karne se bhi nahi hoga
    bool requiresConfirmation = false; // pehle user se pakka poochho
    std::string message;               // UI ko dikhane wali saaf wajah
};

// Default profile delete BLOCKED hai (confirm se bhi nahi; pehle kisi
// aur ko default banao — ProfileStore::remove ka wohi usool). Active
// aur aam profile ke liye confirmation lazmi hai: baghair confirm
// allowed kabhi true nahi hota.
ProfileDeletePolicy evaluateProfileDelete(const std::string& name,
                                          bool isDefault, bool isActive,
                                          bool userConfirmed);

// --- Compatibility Center summary --------------------------------------------

struct CompatibilityCenterRow {
    std::string deviceId;     // andar ka id, UI par naam nahi
    std::string displayName;  // generic naam hi ("Motherboard", "Mouse")
    std::string category;
    CompatibilityStatus status = CompatibilityStatus::UnknownHardware;
    std::string statusLabel;  // "FULLY SUPPORTED" / "DETECTED ONLY" ...
    std::string honestNote;   // support ka jhoota dawa kabhi nahi
    bool mayCommand = false;  // sirf FULLY/PARTIALLY supported par true
};

struct CompatibilitySummary {
    std::vector<CompatibilityCenterRow> rows;  // sirf detected, RAM nahi
    int totalDetected = 0;                     // rows ki ginati (RAM baghair)
    int fullySupported = 0;
    int partiallySupported = 0;
    int detectedOnly = 0;
    int unsupported = 0;
    int conflictDetected = 0;
    int unknownHardware = 0;
    int commandableCount = 0;  // mayCommand wale rows
};

// Sirf present/detected devices ginay jate hain; RAM hamesha bahar hai
// (detect ho tab bhi). Ek hi deviceId dobara aaye to ek hi dafa gina
// jata hai. Model/manufacturer naam row mein kabhi nahi aata.
CompatibilitySummary buildCompatibilitySummary(
    const std::vector<DeviceRecord>& devices);

// --- DPI scaling ---------------------------------------------------------------

// Scale hamesha 100%..200% ke andar rehta hai.
int clampDpiScalePercent(int percent);
// Windows DPI (96 = 100%) se scale percent, clamped.
int dpiScalePercentFromDpi(int dpi);
// Base size ko scale karo (round half up); base <= 0 ho to 0, warna kam
// az kam 1 taake control ghayab na ho jaye.
int scaledDimension(int base, int scalePercent);

struct ScaledSize {
    int width = 0;
    int height = 0;
};
ScaledSize scaledSize(int width, int height, int scalePercent);

// --- Keyboard shortcuts --------------------------------------------------------

enum class ShortcutAction {
    None,
    ShowHome,        // Ctrl+1
    ShowSettings,    // Ctrl+2
    ShowAbout,       // Ctrl+3
    RefreshDetection,// F5 (Check Again, read-only re-detect)
    SaveProfile,     // Ctrl+S
    Quit,            // Ctrl+Q (X button jaisa hi raasta)
    RequestDeleteProfile  // Delete — sirf confirmation maango, delete nahi
};

struct ShortcutResult {
    ShortcutAction action = ShortcutAction::None;
    bool requiresConfirmation = false;  // Delete par hamesha true
    std::string description;
};

// key naam case-insensitive hai ("q", "Q", "F5", "Delete", "1"...).
// Alt ya Shift ke saath walay combo jaan boojh kar None hain taake app
// doosri shortcuts na chheenay. Delete kabhi seedha delete nahi karta.
ShortcutResult mapKeyboardShortcut(bool ctrl, bool alt, bool shift,
                                   const std::string& key);

// --- Performance helpers -------------------------------------------------------

// Aakhri kamyab colour write ki yaad, duplicate write rokne ke liye.
struct ColourWriteState {
    bool hasValue = false;
    std::string deviceId;
    std::string channelKey;
    EffectSettings settings;
};

// True matlab ye write chhod do: wohi device+channel par bilkul wohi
// effect/colour/brightness/speed/direction pehle hi likha ja chuka hai.
// Kuch bhi badla ho (ya pehli write ho) to false — write lazmi hai.
bool shouldSkipDuplicateWrite(const ColourWriteState& last,
                              const std::string& deviceId,
                              const std::string& channelKey,
                              const EffectSettings& settings);

// Ek frame ka budget milliseconds mein. fps 1..240 clamp hota hai
// (60 fps -> ~16.67 ms).
double frameBudgetMs(int fps);
// Frame budget ke andar raha ya nahi.
bool frameWithinBudget(double elapsedMs, int fps);
// Budget mein kitna waqt bacha (kabhi negative nahi).
double remainingFrameBudgetMs(double elapsedMs, int fps);

} // namespace urgb
