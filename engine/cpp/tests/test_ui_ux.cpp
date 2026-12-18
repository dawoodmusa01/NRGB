// N/RGB UI/UX core tests: colour text, presets, apply plan, profile
// preview/duplicate/delete policy, Compatibility Center, DPI, shortcuts,
// performance helpers. Safety: RAM/deselected/unsupported kabhi plan mein
// nahi, Delete kabhi baghair confirmation ke delete nahi karta.
#include "urgb/ui_ux.hpp"
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace urgb;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

static bool near(double a, double b) { return std::fabs(a - b) < 0.01; }

static ApplyChannel channel(const std::string& device, const std::string& key,
                            const std::string& category, bool selected,
                            CompatibilityStatus status =
                                CompatibilityStatus::FullySupported,
                            bool detected = true,
                            const std::string& connection = "usb-hid") {
    ApplyChannel ch;
    ch.deviceId = device;
    ch.channelKey = key;
    ch.category = category;
    ch.connection = connection;
    ch.status = status;
    ch.detected = detected;
    ch.selected = selected;
    return ch;
}

static bool planHas(const ApplyPlan& plan, const std::string& device,
                    const std::string& key) {
    for (const auto& e : plan.entries)
        if (e.deviceId == device && e.channelKey == key) return true;
    return false;
}

static DeviceRecord device(const std::string& id, const std::string& category,
                           CompatibilityStatus status, bool present = true,
                           const std::string& connection = "usb-hid") {
    DeviceRecord d;
    d.id = id;
    d.manufacturer = "SecretBrand";
    d.model = "SecretModel X9000";
    d.category = category;
    d.connection = connection;
    d.status = status;
    d.present = present;
    return d;
}

int main() {
    // --- HEX parse ---
    RgbColor c{1, 2, 3};
    CHECK(parseHexColorInput("#FF8800", c) && c.r == 255 && c.g == 136 && c.b == 0,
          "hex #RRGGBB");
    CHECK(parseHexColorInput("#f80", c) && c.r == 255 && c.g == 136 && c.b == 0,
          "hex #RGB digit double");
    CHECK(parseHexColorInput("  #0a0B0c ", c) && c.r == 10 && c.g == 11 && c.b == 12,
          "hex spaces + mixed case");
    CHECK(parseHexColorInput("00ff00", c) && c.g == 255, "hex baghair #");
    const RgbColor before{9, 9, 9};
    for (const char* bad : {"", "#", "#12", "#1234", "#12345", "#1234567",
                            "#12345678", "#GGGGGG", "#FF 800", "0xFF8800",
                            "#-FF800", "red"}) {
        c = before;
        CHECK(!parseHexColorInput(bad, c) && colorsEqual(c, before),
              "hex invalid reject, out nahi badla");
    }

    // --- RGB text parse ---
    CHECK(parseRgbColorInput("255,136,0", c) && c.r == 255 && c.g == 136 && c.b == 0,
          "rgb r,g,b");
    CHECK(parseRgbColorInput("rgb(255, 136, 0)", c) && c.g == 136, "rgb(...)");
    CHECK(parseRgbColorInput(" RGB( 0 , 0 , 0 ) ", c) && c.r == 0, "RGB case/spaces");
    CHECK(parseRgbColorInput("0,255,128", c) && c.b == 128, "rgb hadd 0/255");
    for (const char* bad : {"", "256,0,0", "0,-1,0", "0,0,300", "1.5,0,0",
                            "255,0", "255,0,0,0", "255,,0", "a,b,c",
                            "rgba(1,2,3,0.5)", "rgb(1,2,3", "rgb 1,2,3",
                            "rgb(1,2,256)", "+5,0,0", "0x10,0,0"}) {
        c = before;
        CHECK(!parseRgbColorInput(bad, c) && colorsEqual(c, before),
              "rgb invalid/range reject, out nahi badla");
    }
    // parseColorInput dono shaklein pehchanta hai.
    CHECK(parseColorInput("#FF8800", c) && c.g == 136, "auto hex");
    CHECK(parseColorInput("rgb(1, 2, 3)", c) && c.b == 3, "auto rgb()");
    CHECK(parseColorInput("1,2,3", c) && c.r == 1, "auto r,g,b");
    CHECK(!parseColorInput("#1234", c) && !parseColorInput("999,0,0", c),
          "auto invalid reject");

    // --- Format + round trip ---
    CHECK(formatHexColor({255, 136, 0}) == "#FF8800", "format hex");
    CHECK(formatHexColor({0, 0, 0}) == "#000000", "format hex black");
    CHECK(formatRgbColor({255, 136, 0}) == "rgb(255, 136, 0)", "format rgb");
    RgbColor round{};
    CHECK(parseHexColorInput(formatHexColor({12, 34, 56}), round) &&
              colorsEqual(round, {12, 34, 56}),
          "hex round trip");
    CHECK(parseRgbColorInput(formatRgbColor({12, 34, 56}), round) &&
              colorsEqual(round, {12, 34, 56}),
          "rgb round trip");

    // --- Presets: naam + colour unique ---
    const auto& presets = colorPresets();
    CHECK(presets.size() >= 12, "presets kam az kam 12");
    std::set<std::string> presetNames;
    std::set<std::string> presetHexes;
    for (const auto& p : presets) {
        CHECK(!p.name.empty(), "preset naam khaali nahi");
        presetNames.insert(p.name);
        presetHexes.insert(formatHexColor(p.color));
    }
    CHECK(presetNames.size() == presets.size(), "preset naam unique");
    CHECK(presetHexes.size() == presets.size(), "preset colour unique");

    // --- Apply plan ---
    EffectSettings settings;
    settings.effect = "static";
    settings.color = {255, 0, 0};
    std::vector<ApplyChannel> channels = {
        channel("mb", "onboard", "motherboard", true),
        channel("mb", "argb1", "argb-header", true),
        channel("mb", "argb2", "argb-header", false),  // deselected header
        channel("mb", "argb3", "argb-header", true),
        channel("mouse", "main", "mouse", true,
                CompatibilityStatus::DetectedOnly),  // unsupported-ish
        channel("kb", "main", "keyboard", true,
                CompatibilityStatus::Unsupported),
        channel("ram1", "main", "ram", true,
                CompatibilityStatus::FullySupported, true, "smbus"),  // RAM
        channel("gpu", "main", "gpu", true,
                CompatibilityStatus::PartiallySupported),
        channel("gone", "main", "fan", true,
                CompatibilityStatus::FullySupported, false),  // not detected
        channel("unk", "main", "usb-controller", true,
                CompatibilityStatus::UnknownHardware),
        channel("conf", "main", "mouse", true,
                CompatibilityStatus::ConflictDetected),
    };
    ApplyPlan all = buildSelectedApplyPlan(channels, settings);
    CHECK(all.ok() && all.entries.size() == 4,
          "all-selected sirf eligible selected (onboard+2 header+gpu)");
    CHECK(planHas(all, "mb", "onboard") && planHas(all, "mb", "argb1") &&
              planHas(all, "mb", "argb3") && planHas(all, "gpu", "main"),
          "all-selected entries sahi");
    CHECK(!planHas(all, "mb", "argb2") && !planHas(all, "mouse", "main") &&
              !planHas(all, "kb", "main") && !planHas(all, "ram1", "main") &&
              !planHas(all, "gone", "main") && !planHas(all, "unk", "main") &&
              !planHas(all, "conf", "main"),
          "deselected/unsupported/RAM/undetected kabhi nahi");
    CHECK(!all.skipped.empty(), "skip wajah ke saath report hote hain");

    // Headers group: sirf selected headers, onboard nahi.
    ApplyPlan headers = buildApplyPlan(
        channels, {{ApplyTargetKind::HeadersGroup, "", ""}}, settings);
    CHECK(headers.entries.size() == 2 && planHas(headers, "mb", "argb1") &&
              planHas(headers, "mb", "argb3") &&
              !planHas(headers, "mb", "onboard"),
          "headers group sirf selected headers");
    // Motherboard group: onboard + selected headers (category motherboard
    // wale channels; header category alag hai to woh is group mein nahi).
    std::vector<ApplyChannel> mbChannels = {
        channel("mb", "onboard", "motherboard", true),
        channel("mb", "argb1", "motherboard", true),
        channel("mb", "argb2", "motherboard", false),
        channel("mouse", "main", "mouse", true),
    };
    ApplyPlan mb = buildApplyPlan(
        mbChannels, {{ApplyTargetKind::MotherboardGroup, "", ""}}, settings);
    CHECK(mb.entries.size() == 2 && !planHas(mb, "mb", "argb2") &&
              !planHas(mb, "mouse", "main"),
          "motherboard group selected motherboard channels only");
    // Per-device: ek device ke selected channels.
    ApplyPlan perDevice = buildApplyPlan(
        channels, {{ApplyTargetKind::Device, "mb", ""}}, settings);
    CHECK(perDevice.entries.size() == 3 && !planHas(perDevice, "gpu", "main"),
          "per-device plan");
    // Single channel: selected ho to entry, deselected ho to skip.
    ApplyPlan single = buildApplyPlan(
        channels, {{ApplyTargetKind::SingleChannel, "mb", "argb1"}}, settings);
    CHECK(single.entries.size() == 1 && planHas(single, "mb", "argb1"),
          "single selected channel");
    ApplyPlan singleOff = buildApplyPlan(
        channels, {{ApplyTargetKind::SingleChannel, "mb", "argb2"}}, settings);
    CHECK(singleOff.entries.empty() && !singleOff.skipped.empty(),
          "single deselected channel kabhi nahi");
    ApplyPlan singleRam = buildApplyPlan(
        channels, {{ApplyTargetKind::SingleChannel, "ram1", "main"}}, settings);
    CHECK(singleRam.entries.empty(), "single RAM channel kabhi nahi");
    ApplyPlan singleMissing = buildApplyPlan(
        channels, {{ApplyTargetKind::SingleChannel, "nope", "main"}}, settings);
    CHECK(singleMissing.entries.empty() && !singleMissing.skipped.empty(),
          "missing channel skip wajah ke saath");
    // Duplicate targets / duplicate channel rows: ek hi entry.
    ApplyPlan dup = buildApplyPlan(
        channels,
        {{ApplyTargetKind::AllSelected, "", ""},
         {ApplyTargetKind::HeadersGroup, "", ""},
         {ApplyTargetKind::SingleChannel, "mb", "argb1"}},
        settings);
    CHECK(dup.entries.size() == all.entries.size(),
          "duplicate targets se duplicate write nahi");
    std::vector<ApplyChannel> dupRows = channels;
    dupRows.push_back(channel("mb", "argb1", "argb-header", true));
    ApplyPlan dupRowPlan = buildSelectedApplyPlan(dupRows, settings);
    CHECK(dupRowPlan.entries.size() == all.entries.size(),
          "duplicate channel row skip");
    // Ghalat settings: zero entry, errors report.
    EffectSettings bad = settings;
    bad.brightness = 101;
    ApplyPlan badPlan = buildSelectedApplyPlan(channels, bad);
    CHECK(!badPlan.ok() && badPlan.entries.empty() && !badPlan.errors.empty(),
          "brightness range se bahar to plan khaali");
    bad = settings;
    bad.effect = "not-a-real-effect";
    CHECK(buildSelectedApplyPlan(channels, bad).entries.empty(),
          "unknown effect to plan khaali");
    bad = settings;
    bad.speed = -1;
    CHECK(buildSelectedApplyPlan(channels, bad).entries.empty(),
          "speed range se bahar to plan khaali");

    // --- Profile preview ---
    Profile profile;
    profile.name = "Gaming";
    DeviceProfileEntry e1;
    e1.selected = true;
    e1.settings.effect = "static";
    DeviceProfileEntry e2;
    e2.selected = true;
    e2.settings.effect = "rainbow";
    DeviceProfileEntry e3;
    e3.selected = false;
    e3.settings.effect = "static";
    profile.devices["mb"] = e1;
    profile.devices["gpu"] = e2;
    profile.devices["mouse"] = e3;
    ProfilePreview preview = buildProfilePreview(profile);
    CHECK(preview.name == "Gaming" && preview.deviceCount == 3 &&
              preview.selectedCount == 2,
          "preview naam/devices/selected");
    CHECK(preview.effects.size() == 2, "preview effects unique");
    CHECK(preview.valid() && preview.validationErrors.empty(),
          "preview valid profile");
    CHECK(preview.summaryText().find("Gaming") != std::string::npos &&
              preview.summaryText().find("2 selected") != std::string::npos,
          "preview summary text");
    Profile broken = profile;
    broken.devices["mb"].settings.brightness = 150;
    broken.devices["gpu"].settings.effect = "bogus-effect";
    broken.devices["mouse"].settings.direction = "sideways";
    ProfilePreview brokenPreview = buildProfilePreview(broken);
    CHECK(!brokenPreview.valid() && brokenPreview.validationErrors.size() == 3,
          "preview saari validation ghaltiyan ek saath");
    Profile emptyProfile;
    emptyProfile.name = "Empty";
    ProfilePreview emptyPreview = buildProfilePreview(emptyProfile);
    CHECK(emptyPreview.deviceCount == 0 && emptyPreview.selectedCount == 0 &&
              emptyPreview.valid(),
          "preview khaali profile");

    // --- Duplicate naam suggestion ---
    CHECK(suggestDuplicateProfileName("Gaming", {"Gaming"}) == "Gaming copy",
          "duplicate pehla copy");
    CHECK(suggestDuplicateProfileName("Gaming", {"Gaming", "Gaming copy"}) ==
              "Gaming copy 2",
          "duplicate copy 2");
    CHECK(suggestDuplicateProfileName(
              "Gaming", {"Gaming", "Gaming copy", "Gaming copy 2"}) ==
              "Gaming copy 3",
          "duplicate copy 3");
    CHECK(suggestDuplicateProfileName("Gaming", {"gaming copy"}) ==
              "Gaming copy 2",
          "duplicate case-insensitive takrao nahi");
    CHECK(suggestDuplicateProfileName("Gaming copy", {"Gaming copy"}) ==
              "Gaming copy 2",
          "copy ka duplicate copy-copy nahi");
    CHECK(suggestDuplicateProfileName("Gaming copy 2",
                                      {"Gaming copy 2", "Gaming copy"}) ==
              "Gaming copy 3",
          "copy 2 ka duplicate agla number");
    std::string longName(64, 'a');
    std::string longSuggestion = suggestDuplicateProfileName(longName, {longName});
    CHECK(longSuggestion.size() <= 64 &&
              longSuggestion.find(" copy") != std::string::npos,
          "duplicate suggestion 64 hadd ke andar");
    std::string err;
    CHECK(validateProfileName(longSuggestion, err),
          "duplicate suggestion valid profile naam");
    CHECK(suggestDuplicateProfileName("", {}) == "Profile copy",
          "khaali naam par bhi suggestion");

    // --- Delete confirmation policy ---
    ProfileDeletePolicy def = evaluateProfileDelete("Default", true, false, true);
    CHECK(def.blocked && !def.allowed, "default delete confirm se bhi block");
    ProfileDeletePolicy defActive =
        evaluateProfileDelete("Default", true, true, true);
    CHECK(defActive.blocked && !defActive.allowed, "default+active delete block");
    ProfileDeletePolicy activeNo =
        evaluateProfileDelete("Gaming", false, true, false);
    CHECK(!activeNo.allowed && activeNo.requiresConfirmation &&
              !activeNo.blocked,
          "active delete baghair confirm nahi");
    ProfileDeletePolicy activeYes =
        evaluateProfileDelete("Gaming", false, true, true);
    CHECK(activeYes.allowed && activeYes.requiresConfirmation,
          "active delete confirm ke baad");
    ProfileDeletePolicy normalNo =
        evaluateProfileDelete("Gaming", false, false, false);
    CHECK(!normalNo.allowed && normalNo.requiresConfirmation,
          "aam delete baghair confirm nahi");
    CHECK(evaluateProfileDelete("Gaming", false, false, true).allowed,
          "aam delete confirm ke baad");
    CHECK(evaluateProfileDelete("", false, false, true).blocked,
          "khaali naam delete block");
    CHECK(!def.message.empty() && !activeNo.message.empty(),
          "delete policy wajah batati hai");

    // --- Compatibility Center summary ---
    std::vector<DeviceRecord> devices = {
        device("mb", "motherboard", CompatibilityStatus::FullySupported),
        device("gpu", "gpu", CompatibilityStatus::PartiallySupported),
        device("mouse", "mouse", CompatibilityStatus::DetectedOnly),
        device("kb", "keyboard", CompatibilityStatus::Unsupported),
        device("unk", "usb-controller", CompatibilityStatus::UnknownHardware),
        device("conf", "mouse", CompatibilityStatus::ConflictDetected),
        device("ram1", "ram", CompatibilityStatus::FullySupported, true, "smbus"),
        device("gone", "fan", CompatibilityStatus::FullySupported, false),
        device("mb", "motherboard", CompatibilityStatus::FullySupported),  // dup
    };
    CompatibilitySummary summary = buildCompatibilitySummary(devices);
    CHECK(summary.totalDetected == 6 && summary.rows.size() == 6,
          "compat sirf detected, RAM/dup/undetected bahar");
    CHECK(summary.fullySupported == 1 && summary.partiallySupported == 1 &&
              summary.detectedOnly == 1 && summary.unsupported == 1 &&
              summary.unknownHardware == 1 && summary.conflictDetected == 1,
          "compat status counts");
    CHECK(summary.commandableCount == 2,
          "compat sirf fully/partially commandable");
    for (const auto& row : summary.rows) {
        CHECK(row.displayName.find("Secret") == std::string::npos &&
                  row.honestNote.find("Secret") == std::string::npos,
              "compat model naam kabhi nahi, generic naam hi");
        CHECK(!row.statusLabel.empty() && !row.honestNote.empty(),
              "compat honest label + note");
        bool expectCommand =
            row.status == CompatibilityStatus::FullySupported ||
            row.status == CompatibilityStatus::PartiallySupported;
        CHECK(row.mayCommand == expectCommand, "compat mayCommand sachha");
        CHECK(row.category != "ram", "compat RAM row nahi");
    }
    CompatibilitySummary emptySummary = buildCompatibilitySummary({});
    CHECK(emptySummary.totalDetected == 0 && emptySummary.rows.empty(),
          "compat khaali list");

    // --- DPI scaling ---
    CHECK(clampDpiScalePercent(50) == 100 && clampDpiScalePercent(100) == 100 &&
              clampDpiScalePercent(150) == 150 &&
              clampDpiScalePercent(200) == 200 &&
              clampDpiScalePercent(400) == 200,
          "dpi clamp 100-200");
    CHECK(dpiScalePercentFromDpi(96) == 100 && dpiScalePercentFromDpi(144) == 150 &&
              dpiScalePercentFromDpi(192) == 200 &&
              dpiScalePercentFromDpi(288) == 200 &&
              dpiScalePercentFromDpi(0) == 100,
          "dpi value se percent clamped");
    CHECK(scaledDimension(100, 100) == 100 && scaledDimension(100, 150) == 150 &&
              scaledDimension(100, 200) == 200 && scaledDimension(100, 50) == 100 &&
              scaledDimension(100, 999) == 200,
          "scaled dimension clamp ke saath");
    CHECK(scaledDimension(0, 150) == 0 && scaledDimension(-10, 150) == 0 &&
              scaledDimension(1, 100) == 1,
          "scaled dimension haddain");
    ScaledSize size = scaledSize(800, 600, 125);
    CHECK(size.width == 1000 && size.height == 750, "scaled size");

    // --- Keyboard shortcuts ---
    CHECK(mapKeyboardShortcut(true, false, false, "1").action ==
              ShortcutAction::ShowHome,
          "Ctrl+1 Home");
    CHECK(mapKeyboardShortcut(true, false, false, "2").action ==
              ShortcutAction::ShowSettings,
          "Ctrl+2 Settings");
    CHECK(mapKeyboardShortcut(true, false, false, "3").action ==
              ShortcutAction::ShowAbout,
          "Ctrl+3 About");
    CHECK(mapKeyboardShortcut(false, false, false, "F5").action ==
              ShortcutAction::RefreshDetection,
          "F5 refresh");
    CHECK(mapKeyboardShortcut(true, false, false, "q").action ==
              ShortcutAction::Quit,
          "Ctrl+Q quit");
    CHECK(mapKeyboardShortcut(true, false, false, "S").action ==
              ShortcutAction::SaveProfile,
          "Ctrl+S save (case-insensitive)");
    ShortcutResult del = mapKeyboardShortcut(false, false, false, "Delete");
    CHECK(del.action == ShortcutAction::RequestDeleteProfile &&
              del.requiresConfirmation,
          "Delete sirf confirmation maangta hai, delete nahi");
    CHECK(mapKeyboardShortcut(false, false, false, "1").action ==
              ShortcutAction::None,
          "baghair Ctrl number kuch nahi");
    CHECK(mapKeyboardShortcut(true, true, false, "q").action ==
              ShortcutAction::None,
          "Alt combo nahi chheen-na");
    CHECK(mapKeyboardShortcut(true, false, true, "1").action ==
              ShortcutAction::None,
          "Shift combo nahi chheen-na");
    CHECK(mapKeyboardShortcut(true, false, false, "F5").action ==
              ShortcutAction::None,
          "Ctrl+F5 mapped nahi");
    CHECK(mapKeyboardShortcut(true, false, false, "Delete").action ==
              ShortcutAction::None,
          "Ctrl+Delete mapped nahi");
    CHECK(mapKeyboardShortcut(false, false, false, "x").action ==
              ShortcutAction::None,
          "unknown key None");

    // --- Performance: duplicate write skip + frame budget ---
    ColourWriteState last;
    CHECK(!shouldSkipDuplicateWrite(last, "mb", "argb1", settings),
          "pehli write skip nahi");
    last.hasValue = true;
    last.deviceId = "mb";
    last.channelKey = "argb1";
    last.settings = settings;
    CHECK(shouldSkipDuplicateWrite(last, "mb", "argb1", settings),
          "bilkul wohi write duplicate skip");
    EffectSettings changed = settings;
    changed.color = {0, 255, 0};
    CHECK(!shouldSkipDuplicateWrite(last, "mb", "argb1", changed),
          "colour badla to write lazmi");
    changed = settings;
    changed.brightness = 80;
    CHECK(!shouldSkipDuplicateWrite(last, "mb", "argb1", changed),
          "brightness badli to write lazmi");
    changed = settings;
    changed.effect = "rainbow";
    CHECK(!shouldSkipDuplicateWrite(last, "mb", "argb1", changed),
          "effect badla to write lazmi");
    CHECK(!shouldSkipDuplicateWrite(last, "mb", "argb2", settings),
          "doosra channel skip nahi");
    CHECK(!shouldSkipDuplicateWrite(last, "gpu", "argb1", settings),
          "doosra device skip nahi");

    CHECK(near(frameBudgetMs(60), 16.67), "60fps budget ~16.67ms");
    CHECK(near(frameBudgetMs(30), 33.33), "30fps budget ~33.33ms");
    CHECK(near(frameBudgetMs(0), 1000.0) && near(frameBudgetMs(9999), 1000.0 / 240),
          "fps clamp 1..240");
    CHECK(frameWithinBudget(10.0, 60) && !frameWithinBudget(20.0, 60),
          "frame budget ke andar/bahar");
    CHECK(near(remainingFrameBudgetMs(10.0, 60), 6.67) &&
              remainingFrameBudgetMs(99.0, 60) == 0.0,
          "remaining budget kabhi negative nahi");

    std::printf("ui_ux tests: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
