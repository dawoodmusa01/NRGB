// Stage 4+5+9 unit tests: effects engine, vendor conflict manager, safety.
// Pure logic only — koi hardware write nahi, RAM test nahi, vendor app ko
// haath lagane wala koi function hai hi nahi (yeh bhi jaancha gaya hai
// ke catalogue sirf pehchan hai aur running-only conflict nahi banta).
#include "urgb/conflict.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/effects_engine.hpp"
#include "urgb/peripheral_drivers.hpp"
#include "urgb/safety.hpp"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

static int failures = 0, passes = 0;
#define CHECK(cond, name) do { \
    if (cond) { std::printf("PASS %s\n", name); ++passes; } \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;

static bool eq(RgbColor a, RgbColor b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
static bool black(RgbColor a) { return eq(a, {0, 0, 0}); }
static int sum(RgbColor a) { return a.r + a.g + a.b; }

static EffectParams params(EffectKind k) {
    EffectParams p;
    p.kind = k;
    p.colors = {{255, 0, 0}};
    p.brightness = 100;
    p.speed = 50;
    return p;
}

int main(int argc, char** argv) {
    EffectsEngine engine;

    // --- Stage 4: catalogue ---
    CHECK(effectDescriptors().size() == 15, "14 effects + off catalogue mein");
    bool allNamed = true;
    for (const char* n : {"static", "rainbow", "breathing", "wave", "color-cycle",
                          "gradient", "flash", "strobe", "pulse", "meteor",
                          "reactive", "temperature", "music", "custom"})
        if (!findEffectDescriptor(n)) allNamed = false;
    CHECK(allNamed, "saare 14 effect naam maujood");
    CHECK(findEffectDescriptor("static")->hardwarePreferred &&
          findEffectDescriptor("rainbow")->hardwarePreferred,
          "static/rainbow hardware-side preferred");
    CHECK(!findEffectDescriptor("meteor")->hardwarePreferred &&
          findEffectDescriptor("music")->needsStreaming &&
          findEffectDescriptor("reactive")->needsStreaming,
          "meteor/music/reactive software streaming");
    EffectKind k;
    CHECK(effectKindFromName("color-cycle", k) && k == EffectKind::ColorCycle &&
          !effectKindFromName("disco", k), "effect naam se kind, ghalat naam refuse");

    // --- Rang parse/format ---
    RgbColor c;
    CHECK(parseHexColorExt("#FF8000", c) && eq(c, {255, 128, 0}), "HEX #RRGGBB parse");
    CHECK(parseHexColorExt("0f0", c) && eq(c, {0, 255, 0}), "HEX #RGB short parse");
    CHECK(parseHexColorExt("0x0000FF", c) && eq(c, {0, 0, 255}), "HEX 0x parse");
    CHECK(!parseHexColorExt("#GGGGGG", c) && !parseHexColorExt("#12345", c),
          "ghalat HEX refuse");
    CHECK(formatHexColor({255, 128, 0}) == "#FF8000", "HEX format");
    CHECK(parseRgbColor("rgb(10, 20, 30)", c) && eq(c, {10, 20, 30}), "RGB parse");
    CHECK(parseRgbColor("1,2,3", c) && eq(c, {1, 2, 3}), "RGB comma parse");
    CHECK(!parseRgbColor("256,0,0", c) && !parseRgbColor("1,2", c),
          "RGB had se bahar / adhoora refuse");
    CHECK(formatRgbColor({1, 2, 3}) == "rgb(1,2,3)", "RGB format");
    CHECK(parseColor("#00FF00", c) && eq(c, {0, 255, 0}) &&
          parseColor("0,0,255", c) && eq(c, {0, 0, 255}), "parseColor dono pehchanta hai");
    CHECK(eq(hsvToRgb(0, 1, 1), {255, 0, 0}) && eq(hsvToRgb(120, 1, 1), {0, 255, 0}),
          "HSV se RGB");
    CHECK(eq(lerpColor({0, 0, 0}, {255, 255, 255}, 0.5), {128, 128, 128}), "lerp darmiyan");
    RgbColor cold = temperatureColor(30, 30, 90), hot = temperatureColor(90, 30, 90);
    CHECK(cold.b > cold.r && hot.r > hot.b, "temperature rang: thanda neela, garam laal");
    CHECK(eq(temperatureColor(5, 30, 90), cold) && eq(temperatureColor(200, 30, 90), hot),
          "temperature range se bahar clamp");

    // --- Stage 4: frames ---
    {
        auto f = engine.render(params(EffectKind::Static), 4, 0);
        CHECK(f.size() == 4 && eq(f[0], {255, 0, 0}) && eq(f[3], {255, 0, 0}),
              "static: saari LEDs ek rang");
        auto p = params(EffectKind::Static); p.brightness = 50;
        f = engine.render(p, 2, 0);
        CHECK(f[0].r == 128, "brightness 50% par rang aadha");
        p.brightness = 0;
        CHECK(black(engine.render(p, 2, 0)[0]), "brightness 0 = kaala");
        CHECK(engine.render(params(EffectKind::Static), 0, 0).empty(),
              "ledCount 0 = khaali frame");
        CHECK(black(engine.render(params(EffectKind::Off), 3, 100)[1]), "off = kaala");
    }
    {
        auto f = engine.render(params(EffectKind::Rainbow), 8, 0);
        CHECK(!eq(f[0], f[4]), "rainbow: LEDs par rang alag");
        auto p = params(EffectKind::Rainbow);
        auto fwd = engine.render(p, 8, 500);
        RgbColor fwd0 = fwd[0];
        p.direction = EffectDirection::Reverse;
        auto rev = engine.render(p, 8, 500);
        CHECK(!eq(fwd0, rev[0]), "reverse direction frame badal deta hai");
        p.direction = EffectDirection::Alternate;
        RgbColor a0 = engine.render(p, 8, 0)[0];
        RgbColor a1 = engine.render(p, 8, 4000)[0];
        CHECK(eq(a0, a1), "alternate ping-pong wapas aata hai");
    }
    {
        CHECK(black(engine.render(params(EffectKind::Breathing), 2, 0)[0]),
              "breathing shuru mein andhera");
        CHECK(engine.render(params(EffectKind::Breathing), 2, 1000)[0].r == 255,
              "breathing aadhe cycle par poori roshni");
        auto p = params(EffectKind::Breathing); p.speed = 0;
        CHECK(eq(engine.render(p, 2, 0)[0], engine.render(p, 2, 5000)[0]),
              "speed 0 = frame ruka hua");
        CHECK(black(engine.render(params(EffectKind::Pulse), 2, 0)[0]) &&
              engine.render(params(EffectKind::Pulse), 2, 1000)[0].r == 255,
              "pulse ubhaar");
    }
    {
        auto f = engine.render(params(EffectKind::Wave), 10, 0);
        bool varies = false;
        for (size_t i = 1; i < f.size(); ++i) if (!eq(f[i], f[0])) varies = true;
        CHECK(varies, "wave: roshni LEDs par badalti hai");
        auto p = params(EffectKind::Gradient);
        p.colors = {{255, 0, 0}, {0, 0, 255}};
        f = engine.render(p, 10, 0);
        CHECK(f[0].r > f[0].b && f[5].b > f[5].r, "gradient spatial rang");
        p = params(EffectKind::ColorCycle);
        p.colors = {{255, 0, 0}, {0, 0, 255}};
        CHECK(eq(engine.render(p, 3, 0)[0], {255, 0, 0}) &&
              eq(engine.render(p, 3, 1000)[0], {0, 0, 255}),
              "color-cycle sequence badalta hai");
    }
    {
        CHECK(engine.render(params(EffectKind::Flash), 2, 0)[0].r == 255 &&
              black(engine.render(params(EffectKind::Flash), 2, 500)[0]),
              "flash on/off");
        CHECK(engine.render(params(EffectKind::Strobe), 2, 0)[0].r == 255 &&
              black(engine.render(params(EffectKind::Strobe), 2, 100)[0]),
              "strobe chhoti chamak");
        auto f = engine.render(params(EffectKind::Meteor), 10, 0);
        CHECK(sum(f[0]) > sum(f[5]), "meteor sar roshan, dum ghulti hai");
    }
    {
        EffectsEngine e2;
        auto p = params(EffectKind::Reactive);
        p.reactiveBase = {10, 10, 10};
        CHECK(eq(e2.render(p, 4, 0)[0], {10, 10, 10}), "reactive trigger se pehle base");
        e2.reactiveTrigger(-1, 0);
        int at0 = sum(e2.render(p, 4, 0)[0]);
        int at600 = sum(e2.render(p, 4, 600)[0]);
        int at3000 = sum(e2.render(p, 4, 3000)[0]);
        CHECK(at0 > at600 && at600 > at3000, "reactive chamak decay hoti hai");
        e2.clearReactive();
        CHECK(eq(e2.render(p, 4, 0)[0], {10, 10, 10}), "reactive clear ke baad base");
        e2.reactiveTrigger(2, 0);
        auto f = e2.render(p, 4, 0);
        CHECK(sum(f[2]) > sum(f[0]), "reactive sirf trigger wali LED");
    }
    {
        auto p = params(EffectKind::Temperature);
        p.temperatureC = 30;
        RgbColor lo = engine.render(p, 2, 0)[0];
        p.temperatureC = 90;
        RgbColor hi = engine.render(p, 2, 0)[0];
        CHECK(lo.b > lo.r && hi.r > hi.b, "temperature effect rang badalta hai");
        p = params(EffectKind::Music);
        p.musicLevel = 0.0;
        CHECK(black(engine.render(p, 10, 0)[0]), "music level 0 = khamoshi, andhera");
        p.musicLevel = 0.5;
        auto f = engine.render(p, 10, 0);
        CHECK(!black(f[0]) && black(f[9]), "music VU: aadhi LEDs roshan");
        EffectsEngine e3;
        e3.smoothMusicLevel(0.0, 0);
        double spiked = e3.smoothMusicLevel(1.0, 16);
        CHECK(spiked > 0.0 && spiked < 1.0, "music smoothing uchhaal naram karta hai");
    }
    {
        auto p = params(EffectKind::Custom);
        CHECK(black(engine.render(p, 2, 0)[0]), "custom keyframe na ho to andhera");
        p.keyframes = {{0, {255, 0, 0}, 100}, {2000, {0, 0, 255}, 100}};
        p.customLoopMs = 4000;
        CHECK(eq(engine.render(p, 2, 0)[0], {255, 0, 0}), "custom pehla keyframe");
        RgbColor mid = engine.render(p, 2, 1000)[0];
        CHECK(mid.r > 100 && mid.b > 100, "custom darmiyan interpolate");
        CHECK(eq(engine.render(p, 2, 2000)[0], {0, 0, 255}), "custom doosra keyframe");
        CHECK(eq(engine.render(p, 2, 4000)[0], {255, 0, 0}), "custom loop wapas");
    }
    {
        auto p = params(EffectKind::Static);
        p.zones = {{2, 2, true, 0.0}};
        auto f = engine.render(p, 6, 0);
        CHECK(black(f[0]) && eq(f[2], {255, 0, 0}) && black(f[4]),
              "zone ke bahar andhera, andar roshni");
        p.zones = {{0, 6, false, 0.0}};
        CHECK(black(engine.render(p, 6, 0)[3]), "disabled zone kaala");
        p.zones = {{4, 99, true, 0.0}};  // had se bahar clamp
        f = engine.render(p, 6, 0);
        CHECK(black(f[0]) && eq(f[5], {255, 0, 0}), "zone frame ke andar clamp");
    }
    {
        // Buffer reuse: capacity na badle to per-frame allocation nahi.
        engine.render(params(EffectKind::Rainbow), 64, 0);
        size_t cap = engine.bufferCapacity();
        engine.render(params(EffectKind::Rainbow), 32, 16);
        engine.render(params(EffectKind::Rainbow), 64, 32);
        CHECK(engine.bufferCapacity() == cap, "frame buffer reuse, capacity wahi");
        RgbColor external[3];
        engine.renderInto(params(EffectKind::Static), external, 0);
        CHECK(eq(external[2], {255, 0, 0}), "renderInto caller ke buffer mein");
    }

    // --- Stage 5: conflict ---
    // Generic categories only: no other software is named. Real
    // process matching is by hashed fingerprint (hash-only test in
    // test_conflict_guard); generic names below are categories.
    CHECK(vendorAppCatalogue().size() == 7,
          "vendor catalogue 5 RGB categories + 2 companions");
    bool allApps = true;
    for (const char* n : {"External Lighting Controller",
                          "Motherboard Lighting Service",
                          "Peripheral Lighting Service",
                          "Cooling & Fan Lighting Service",
                          "Memory Lighting Service",
                          "System Telemetry Utility",
                          "Frame Overlay Utility"})
        if (!findVendorAppByName(n)) allApps = false;
    CHECK(allApps, "saari generic categories catalogue mein");
    const auto* msi = findVendorAppByProcess("motherboard-lighting.exe");
    CHECK(msi && msi->name == "Motherboard Lighting Service", "process naam se pehchan (.exe samet)");
    CHECK(findVendorAppByProcess("mb-rgb-service") &&
          findVendorAppByProcess("mb-rgb-service")->name == "Motherboard Lighting Service",
          "service naam se pehchan, case-insensitive");
    CHECK(!findVendorAppByProcess("notepad.exe"), "anjaan process pehchana nahi jata");
    {
        ConflictManager cm;
        ConflictObservation obs;
        obs.application = "Motherboard Lighting Service";
        obs.processOrService = "Motherboard Lighting Service";
        obs.deviceId = "motherboard-1";
        obs.evidence = OwnershipEvidence::VendorAppRunningOnly;
        CHECK(cm.observe(obs) == ConflictVerdict::RunningOnlyNotConflict &&
              !cm.hasConflict("motherboard-1") && cm.mayWrite("motherboard-1"),
              "sirf Motherboard Lighting Service chal raha = conflict NAHI");
        obs.evidence = OwnershipEvidence::VerifiedVendorOwned;
        CHECK(cm.observe(obs) == ConflictVerdict::ConflictReadOnly &&
              cm.isReadOnly("motherboard-1") && !cm.mayWrite("motherboard-1"),
              "verified vendor-owned = device read-only");
        CHECK(cm.mayWrite("fan-1"), "conflict sirf usi device par, baaki chalte hain");
        const auto* rec = cm.record("motherboard-1");
        CHECK(rec && rec->application == "Motherboard Lighting Service" &&
              rec->currentOwner == "vendor" && !rec->reason.empty() &&
              !rec->resolution.empty() && rec->safeRecovery.size() >= 3,
              "conflict record: app/device/reason/owner/resolution/safe recovery");
        CHECK(rec->resolution.find("release") != std::string::npos,
              "resolution safe raasta hai (release ya read-only)");
        auto info = ConflictManager::toConflictInfo(*rec);
        CHECK(info.application == "Motherboard Lighting Service" && info.deviceId == "motherboard-1",
              "ConflictInfo adapter ownership manager ke liye");
        obs.evidence = OwnershipEvidence::VerifiedFree;
        CHECK(cm.observe(obs) == ConflictVerdict::NoConflict &&
              !cm.hasConflict("motherboard-1"),
              "verified free par record saaf (ownership khud nahi liya)");
        obs.evidence = OwnershipEvidence::UnknownOwnership;
        obs.deviceId = "gpu-1";
        CHECK(cm.observe(obs) == ConflictVerdict::UnknownOwnershipReadOnly &&
              cm.isReadOnly("gpu-1") && cm.record("gpu-1")->currentOwner == "unknown",
              "unknown ownership = ehtiyaatan read-only");
        obs.evidence = OwnershipEvidence::ExclusiveAccessConflict;
        obs.deviceId = "gpu-2";
        obs.application = "";
        obs.processOrService = "peripheral-lighting.exe";
        CHECK(cm.observe(obs) == ConflictVerdict::ConflictReadOnly &&
              cm.record("gpu-2")->application == "Peripheral Lighting Service",
              "exclusive-access conflict, app process se pehchana");
        CHECK(cm.records().size() == 2, "records ginati device-level");
        cm.clear("gpu-1");
        CHECK(!cm.hasConflict("gpu-1") && cm.hasConflict("gpu-2"), "clear sirf ek device");
        cm.clearAll();
        CHECK(cm.records().empty(), "clearAll");
    }

    // --- Stage 9: safety ---
    CHECK(identifyVoltage("5V ARGB header") == InterfaceVoltage::V5Addressable,
          "5V ARGB pehchan");
    CHECK(identifyVoltage("3-pin addressable") == InterfaceVoltage::V5Addressable,
          "3-pin addressable pehchan");
    CHECK(identifyVoltage("12V RGB 4-pin") == InterfaceVoltage::V12AnalogRgb,
          "12V analog pehchan");
    CHECK(identifyVoltage("RGB header") == InterfaceVoltage::Unknown,
          "sirf RGB likha ho to pehchan nahi, guess nahi");
    CHECK(identifyVoltage("5V 12V combo") == InterfaceVoltage::Unknown,
          "dono nishaniyan = unknown");
    {
        std::string err;
        CHECK(voltageCompatible(InterfaceVoltage::V5Addressable,
                                InterfaceVoltage::V5Addressable, err),
              "5V header + 5V device theek");
        CHECK(!voltageCompatible(InterfaceVoltage::V5Addressable,
                                 InterfaceVoltage::V12AnalogRgb, err) &&
              err.find("mismatch") != std::string::npos,
              "5V/12V mismatch refuse");
        CHECK(!voltageCompatible(InterfaceVoltage::Unknown,
                                 InterfaceVoltage::V5Addressable, err),
              "unknown voltage refuse");
    }
    auto validReq = [] {
        CommandRequest r;
        r.deviceId = "asus-board-lighting-0b05-19af";
        r.status = CompatibilityStatus::PartiallySupported;
        r.category = "motherboard";
        r.transport = TransportKind::UsbHid;
        r.ownershipGranted = true;
        r.identityVerified = true;  // pehchan pakki, warna refuse
        r.devicePresent = true;
        r.settings.effect = "static";
        r.verifiedEffects = {"static", "rainbow"};
        r.ledCount = 30;
        r.payloadBytes = 65;
        return r;
    };
    CHECK(validateCommand(validReq()).allowed, "sahi command allowed");
    {
        auto r = validReq(); r.category = "ram";
        r.status = CompatibilityStatus::FullySupported;
        auto v = validateCommand(r);
        CHECK(!v.allowed && v.error == SafetyError::RamGate,
              "RAM gate status badalne par bhi band");
        r = validReq(); r.transport = TransportKind::Smbus;
        v = validateCommand(r);
        CHECK(!v.allowed && v.error == SafetyError::BlindSmbus,
              "blind SMBus refuse");
        r.smbusVerifiedRecord = true; r.smbusAddressKnown = true;
        CHECK(validateCommand(r).allowed,
              "verified record + address ke saath SMBus (RAM ke ilawa) allowed");
        r = validReq(); r.status = CompatibilityStatus::UnknownHardware;
        CHECK(!validateCommand(r).allowed, "unknown hardware command refuse");
        r = validReq(); r.status = CompatibilityStatus::DetectedOnly;
        CHECK(!validateCommand(r).allowed, "detected-only command refuse");
        r = validReq(); r.ownershipGranted = false;
        CHECK(validateCommand(r).error == SafetyError::OwnershipNotGranted,
              "ownership ke baghair refuse");
        r = validReq(); r.conflictReadOnly = true;
        CHECK(validateCommand(r).error == SafetyError::ConflictReadOnly,
              "conflict read-only par refuse");
        r = validReq(); r.voltageCheck = true;
        r.headerVoltage = InterfaceVoltage::V5Addressable;
        r.deviceVoltage = InterfaceVoltage::V12AnalogRgb;
        CHECK(validateCommand(r).error == SafetyError::VoltageMismatch,
              "voltage mismatch command refuse");
        r.deviceVoltage = InterfaceVoltage::Unknown;
        CHECK(validateCommand(r).error == SafetyError::VoltageUnknown,
              "voltage unknown command refuse");
        r.deviceVoltage = InterfaceVoltage::V5Addressable;
        CHECK(validateCommand(r).allowed, "voltage mil jaye to allowed");
        r = validReq(); r.settings.effect = "disco";
        CHECK(validateCommand(r).error == SafetyError::UnknownEffect,
              "catalogue se bahar effect refuse");
        r = validReq(); r.settings.effect = "meteor";
        CHECK(validateCommand(r).error == SafetyError::EffectNotVerified,
              "device ke liye unverified effect refuse");
        r = validReq(); r.settings.brightness = 150;
        CHECK(validateCommand(r).error == SafetyError::BrightnessOutOfRange,
              "brightness had se bahar refuse");
        r = validReq(); r.settings.speed = -1;
        CHECK(validateCommand(r).error == SafetyError::SpeedOutOfRange,
              "speed had se bahar refuse");
        r = validReq(); r.settings.direction = "sideways";
        CHECK(validateCommand(r).error == SafetyError::InvalidDirection,
              "ghalat direction refuse");
        r = validReq(); r.ledCount = 99999;
        CHECK(validateCommand(r).error == SafetyError::LedCountInvalid,
              "LED count had se bahar refuse");
        r = validReq(); r.payloadBytes = 99999;
        CHECK(validateCommand(r).error == SafetyError::PayloadTooLarge,
              "payload had se bada refuse");
        r = validReq(); r.deviceId = "";
        CHECK(validateCommand(r).error == SafetyError::UnknownDevice,
              "khaali device id refuse");
    }
    {
        RetryPolicy rp;  // 2 retries, 50ms base, x2, cap 1000
        CHECK(rp.delayForAttempt(0) == 50 && rp.delayForAttempt(1) == 100 &&
              rp.delayForAttempt(2) == 200, "backoff dugna hota hai");
        CHECK(rp.delayForAttempt(10) == 1000, "backoff cap par rukta hai");
        CHECK(rp.totalBudgetMs() == 150, "retry budget majmua");
        CHECK(rp.shouldRetry(FailureKind::TransientTimeout, 0) &&
              rp.shouldRetry(FailureKind::DeviceBusy, 1) &&
              !rp.shouldRetry(FailureKind::TransientTimeout, 2),
              "aarzi masle par bounded retry");
        CHECK(!rp.shouldRetry(FailureKind::Validation, 0) &&
              !rp.shouldRetry(FailureKind::Conflict, 0) &&
              !rp.shouldRetry(FailureKind::Permission, 0),
              "validation/conflict/permission par retry nahi");
        rp.maxRetries = 99;
        CHECK(rp.clampedRetries() == 5, "retries ki sakht had 5");
        rp.maxRetries = -3;
        CHECK(rp.clampedRetries() == 0 && !rp.shouldRetry(FailureKind::DeviceBusy, 0),
              "retries band bhi ho sakti hain");
    }
    {
        TimeoutPolicy tp{0, 999999, 500};
        auto cl = tp.clamped();
        CHECK(cl.probeMs == 10 && cl.writeMs == 10000 && cl.restoreMs == 500,
              "timeout values clamp");
        CHECK(tp.deadlineMs(1000, 250) == 1250 && !tp.expired(1000, 250, 1249) &&
              tp.expired(1000, 250, 1250), "deadline/expiry hisaab");
    }
    {
        RollbackJournal journal(2);
        JournalEntry e;
        e.deviceId = "dev-1";
        e.previous.effect = "rainbow";
        e.previous.brightness = 80;
        e.restoreSupported = true;
        e.recordedAtMs = 100;
        journal.record(e);
        auto plan = journal.plan("dev-1");
        CHECK(plan && plan->supported && plan->settings.effect == "rainbow" &&
              plan->settings.brightness == 80 && plan->steps.size() >= 3,
              "rollback plan pichli setting ke saath");
        CHECK(!journal.plan("anjaan"), "journal mein na ho to plan nahi");
        e.deviceId = "dev-2"; e.restoreSupported = false;
        journal.record(e);
        plan = journal.plan("dev-2");
        CHECK(plan && !plan->supported &&
              plan->steps[0].find("supported nahi") != std::string::npos,
              "restore unsupported par saaf plan, jhooti kamyabi nahi");
        e.deviceId = "dev-3"; journal.record(e);  // had 2: sab se purani niklegi
        CHECK(journal.size() == 2 && !journal.has("dev-1") && journal.has("dev-3"),
              "journal bounded, purani entry nikli");
        journal.markRestored("dev-3");
        CHECK(!journal.has("dev-3"), "markRestored entry hata deta hai");
    }
    {
        ErrorLog log(3);
        for (int i = 0; i < 5; ++i)
            log.add({i * 10, "safety", SafetyError::BlindSmbus, "dev-1", "refuse"});
        CHECK(log.entries().size() == 3, "error log bounded");
        CHECK(log.countByCode(SafetyError::BlindSmbus) == 3 &&
              log.countByCode(SafetyError::RamGate) == 0, "error ginati code ke hisaab se");
        std::string line = log.format(log.entries().back());
        CHECK(line.find("blind-smbus") != std::string::npos &&
              line.find("dev-1") != std::string::npos, "error log line saaf");
    }

    // --- Device database / catalog / driver skeletons (2026-12-12) ---
    // Sainkadon entries pehchan ke liye hain, command ke liye nahi:
    // supported dawa sirf verified motherboard lighting 19AF ka hai, baaki sab
    // DETECTED ONLY / UNSUPPORTED / UNKNOWN, aur har skeleton driver
    // apply par saaf error deta hai, transport ko haath nahi lagata.
    {
        namespace fs = std::filesystem;
        // argv[1] data file ka path ho sakta hai (ctest doosre
        // tests ko yehi deta hai) ya data directory. Us ke baad
        // cwd-relative raaste fallback hain.
        auto findData = [&](const char* name) {
            if (argc > 1) {
                fs::path given = argv[1];
                if (given.filename() == name && fs::exists(given))
                    return given;
                if (fs::exists(given / name)) return given / name;
                if (given.has_parent_path() &&
                    fs::exists(given.parent_path() / name))
                    return given.parent_path() / name;
            }
            for (const char* dir : {"data", "../data", "../../data",
                                    "../../../data"}) {
                fs::path p = fs::path(dir) / name;
                if (fs::exists(p)) return p;
            }
            return fs::path("data") / name;
        };
        struct CountingTransport : IHidTransport {
            std::vector<HidDeviceInfo> devices;
            int opens = 0;
            std::vector<HidDeviceInfo> enumerate() override { return devices; }
            std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                              std::string& error) override {
                ++opens;
                error = "mock: open band hai, skeleton ko kholna hi nahi chahiye";
                return nullptr;
            }
        };
        std::string err;
        DeviceDatabase db;
        CHECK(db.load(findData("device-database.json"), err),
              "device database load (verified + identification tiers)");
        CHECK(db.devices().size() == 4,
              "verified records sirf 4 (owner ke PC ke)");
        CHECK(db.identificationRecords().size() >= 400,
              "identification records sainkadon (400+)");
        CHECK(db.supportedRecordCount() == 1,
              "supported dawa sirf ek: verified motherboard lighting 19AF");
        bool onlyBoardLightingSupported = true, identNeverSupported = true,
             ramAlwaysDetectedOnly = true;
        for (const auto& d : db.devices())
            if (mayReceiveCommands(d.status) &&
                !(d.vid == 0x0B05 && d.pid == 0x19AF))
                onlyBoardLightingSupported = false;
        int exactModels = 0, vendorFamilies = 0, ramRecords = 0;
        std::set<std::string> identFamilies;
        for (const auto& r : db.identificationRecords()) {
            if (mayReceiveCommands(r.device.status)) identNeverSupported = false;
            if (r.isRam()) {
                ++ramRecords;
                if (r.device.status != CompatibilityStatus::DetectedOnly ||
                    r.device.connection != "smbus")
                    ramAlwaysDetectedOnly = false;
            } else if (r.vendorFamilyOnly()) ++vendorFamilies;
            else ++exactModels;
            identFamilies.insert(r.driverFamily);
        }
        CHECK(onlyBoardLightingSupported, "19AF ke ilawa koi supported nahi");
        CHECK(identNeverSupported,
              "identification record kabhi supported nahi");
        CHECK(exactModels >= 400 && vendorFamilies >= 30 && ramRecords >= 10,
              "exact model + vendor-family + RAM records ki ginati");
        CHECK(ramAlwaysDetectedOnly,
              "RAM records hamesha DETECTED ONLY, SMBus, screen se bahar");

        // Research catalog: sainkadon entries, sab UNKNOWN.
        std::vector<ResearchEntry> catalog;
        CHECK(loadResearchCatalog(findData("research-catalog.json"), catalog, err),
              "research catalog load");
        CHECK(catalog.size() >= 350, "research catalog sainkadon entries (350+)");
        std::set<std::string> brands;
        bool allUnknown = true, allComplete = true;
        for (const auto& e : catalog) {
            brands.insert(e.manufacturer);
            if (e.status != CompatibilityStatus::UnknownHardware) allUnknown = false;
            if (e.ecosystem.empty() || e.connection.empty() ||
                e.researchNote.empty() || e.categories.empty())
                allComplete = false;
        }
        CHECK(allUnknown, "catalog ki har entry UNKNOWN HARDWARE");
        CHECK(brands.size() >= 120, "catalog mein 120+ manufacturers");
        CHECK(allComplete,
              "har entry: ecosystem/categories/connection/research note");

        // Pehchan ki haden: verified > exact > vendor-family > unknown.
        auto idBoardLighting = db.identify(0x0B05, 0x19AF);
        CHECK(idBoardLighting.kind == IdentificationKind::VerifiedRecord &&
                  idBoardLighting.mayReceiveCommands(),
              "19AF verified, command ki ijazat sirf isay");
        auto idMsi = db.identify(0x1462, 0x7D75);
        CHECK(idMsi.kind == IdentificationKind::ExactModel &&
                  !idMsi.mayReceiveCommands() &&
                  idMsi.identification->device.manufacturer == "MSI",
              "MSI exact model pehchana gaya, command nahi");
        auto idFamily = db.identify(0x1532, 0xFFFF);
        CHECK(idFamily.kind == IdentificationKind::VendorFamilyOnly &&
                  !idFamily.mayReceiveCommands(),
              "anjaan Razer PID: sirf maker pakka, model ka andaza nahi");
        auto idUnknown = db.identify(0x1234, 0x5678);
        CHECK(idUnknown.kind == IdentificationKind::Unknown &&
                  !idUnknown.mayReceiveCommands(),
              "bilkul anjaan hardware UNKNOWN, command kabhi nahi");

        // Jhooti supported claim file se bhi nahi chalti.
        {
            fs::path dir = fs::temp_directory_path() / "nrgb-db-test";
            fs::create_directories(dir);
            fs::path f = dir / "db.json";
            {
                std::ofstream out(f);
                out << R"({"devices":[{"id":"fake","manufacturer":"X","model":"Y",)"
                       R"("category":"motherboard","connection":"usb-hid",)"
                       R"("vid":"0x1462","pid":"0x7D75","effects":["static"],)"
                       R"("driverVersion":"x1","status":"FULLY SUPPORTED"}],)"
                       R"("identificationRecords":[{"id":"fake2","manufacturer":"X",)"
                       R"("model":"Z","category":"ram","connection":"smbus",)"
                       R"("vid":"0x0000","pid":"0x0000","status":"FULLY SUPPORTED",)"
                       R"("driverFamily":"ram-smbus-out-of-scope"}]})";
            }
            DeviceDatabase fakeDb;
            CHECK(fakeDb.load(f, err) && fakeDb.supportedRecordCount() == 0 &&
                      fakeDb.identificationRecords().size() == 1 &&
                      fakeDb.identificationRecords()[0].device.status ==
                          CompatibilityStatus::DetectedOnly,
                  "jhooti supported claim load par downgrade (device + RAM)");
            fs::remove_all(dir);
        }

        // Driver family catalog data file se milta hai.
        CHECK(driverFamilyCatalog().size() >= 35,
              "driver family skeletons 35+ families");
        bool descriptorsHonest = true, exactIdsInDb = true;
        for (const auto& fam : driverFamilyCatalog()) {
            if (fam.protocolVerified || fam.zonesKnown || fam.modesKnown ||
                fam.directModeKnown)
                descriptorsHonest = false;
            if (db.identificationCountForFamily(fam.familyId) == 0)
                descriptorsHonest = false;
            for (const auto& id : fam.exactIds) {
                const auto* r = db.findIdentification(id.first, id.second);
                if (!r || r->driverFamily != fam.familyId) exactIdsInDb = false;
            }
        }
        CHECK(descriptorsHonest,
              "koi family protocol-verified nahi, har family ke records hain");
        CHECK(exactIdsInDb,
              "skeleton exact IDs identification records se milte hain");
        bool everyIdentFamilyHasDriver = true;
        for (const auto& famId : identFamilies)
            if (famId != "ram-smbus-out-of-scope" && !findDriverFamily(famId))
                everyIdentFamilyHasDriver = false;
        CHECK(everyIdentFamilyHasDriver,
              "har identification family ka skeleton driver hai (RAM ke ilawa)");

        // Har skeleton: probe sirf exact pehchan, apply/restore error,
        // transport kabhi khulta nahi (opens == 0).
        auto transport = std::make_shared<CountingTransport>();
        auto skeletons = makeSkeletonDrivers(transport);
        CHECK(skeletons.size() == driverFamilyCatalog().size(),
              "registry: har family ka ek skeleton driver");
        bool allRefuse = true, probeExactOnly = true;
        for (size_t i = 0; i < skeletons.size(); ++i) {
            const auto& fam = driverFamilyCatalog()[i];
            DeviceRecord rec;
            rec.id = "test-" + fam.familyId;
            rec.manufacturer = fam.manufacturer;
            rec.category = fam.categories.empty() ? "unknown" : fam.categories[0];
            rec.connection = "usb-hid";
            rec.status = CompatibilityStatus::DetectedOnly;
            if (!fam.exactIds.empty()) {
                rec.vid = fam.exactIds[0].first;
                rec.pid = fam.exactIds[0].second;
                if (!skeletons[i]->probe(rec, err)) probeExactOnly = false;
            } else {
                rec.vid = fam.vendorIds.empty() ? 0x1234 : fam.vendorIds[0];
                rec.pid = 0x9999;
                if (skeletons[i]->probe(rec, err)) probeExactOnly = false;
            }
            std::string applyErr, restoreErr;
            if (skeletons[i]->apply(rec, EffectSettings{}, applyErr) ||
                applyErr.empty())
                allRefuse = false;
            if (skeletons[i]->restore(rec, restoreErr) || restoreErr.empty())
                allRefuse = false;
            // Supported/RAM record skeleton kabhi claim nahi karta.
            DeviceRecord ram = rec;
            ram.category = "ram";
            ram.connection = "smbus";
            if (skeletons[i]->probe(ram, err)) probeExactOnly = false;
        }
        CHECK(probeExactOnly,
              "skeleton probe sirf exact pehchan par haan, RAM par kabhi nahi");
        CHECK(allRefuse, "har skeleton apply/restore par saaf error deta hai");
        CHECK(transport->opens == 0,
              "skeleton drivers transport kholte hi nahi, command zero");
        // motherboard lighting skeleton verified 19AF ko claim nahi karta (do driver
        // ek device ke dawedar kabhi nahi).
        AsusBoardLightingFamilyDriver boardLightingSkeleton(transport);
        const DeviceRecord* boardLighting = db.findById("asus-board-lighting-0b05-19af");
        CHECK(boardLighting && !boardLightingSkeleton.probe(*boardLighting, err),
              "motherboard lighting skeleton 19AF claim nahi karta, woh real driver ka hai");
        MsiBoardDriver msiSkeleton(transport);
        CHECK(msiSkeleton.name() == "msi-board" &&
                  !msiSkeleton.descriptor().protocolVerified,
              "named skeleton: MSI Motherboard Lighting, protocol unverified saaf");


        // Detector registry: exact pehchan ek family, anjaan koi nahi,
        // verified 19AF skeleton ka dawa nahi.
        {
            DetectorRegistry registry(driverFamilyCatalog());
            const auto* msiFam = registry.unambiguousFamily(0x1462, 0x7D75);
            CHECK(msiFam && msiFam->familyId == "msi-board",
                  "registry: MSI exact ID ek hi family");
            CHECK(registry.matchCandidates(0x0B05, 0x19AF).empty(),
                  "registry: verified 19AF skeleton claim nahi karta");
            CHECK(registry.matchCandidates(0x1234, 0x5678).empty() &&
                      !registry.unambiguousFamily(0x1234, 0x5678),
                  "registry: anjaan hardware ka koi dawedar nahi");
            const auto* corsairFam =
                registry.unambiguousFamily(0x1B1C, 0x1B13);
            CHECK(corsairFam && corsairFam->familyId == "corsair-sdk" &&
                      corsairFam->transport == FamilyTransportKind::UsbHid,
                  "registry: Corsair K70 exact pehchan, USB HID transport");
            CHECK(std::string(toString(FamilyTransportKind::Smbus)).find("band") !=
                      std::string::npos,
                  "transport: SMBus band saaf likha hai");
        }

        // Detection: exact naam ke saath, vendor-family UNKNOWN maker
        // ke saath, anjaan UNKNOWN, RAM screen par nahi.
        transport->devices = {
            {"mock-msi", 0x1462, 0x7D75, 0xFF00, 0, 64, 64, 64},
            {"mock-razer-unknown-pid", 0x1532, 0xFFFF, 0xFF00, 0, 64, 64, 64},
            {"mock-unknown", 0x1234, 0x5678, 0xFF00, 0, 64, 64, 64},
        };
        DetectionEngine detection(db, transport);
        auto result = detection.scan();
        bool msiNamed = false, razerUnknownNamed = false, unknownPlain = false,
             ramOnScreen = false, anyNewCommandable = false;
        for (const auto& d : result.devices) {
            if (d.vid == 0x1462 && d.pid == 0x7D75)
                msiNamed = d.present &&
                           d.status == CompatibilityStatus::DetectedOnly &&
                           d.manufacturer == "MSI";
            if (d.vid == 0x1532)
                razerUnknownNamed =
                    d.present &&
                    d.status == CompatibilityStatus::UnknownHardware &&
                    d.manufacturer == "Razer";
            if (d.vid == 0x1234)
                unknownPlain =
                    d.present &&
                    d.status == CompatibilityStatus::UnknownHardware &&
                    d.manufacturer == "Unknown";
            if (d.category == "ram" && d.id.rfind("ram-", 0) == 0)
                ramOnScreen = true;
            if (d.present && mayReceiveCommands(d.status) &&
                d.id != "asus-board-lighting-0b05-19af")
                anyNewCommandable = true;
        }
        CHECK(msiNamed, "detection: MSI exact model naam ke saath DETECTED ONLY");
        CHECK(razerUnknownNamed,
              "detection: vendor-family UNKNOWN, maker ka naam saath");
        CHECK(unknownPlain, "detection: anjaan UNKNOWN HARDWARE");
        CHECK(!ramOnScreen, "detection: RAM identification records screen par nahi");
        CHECK(!anyNewCommandable,
              "detection: present finds mein koi commandable nahi (19AF ke ilawa)");
        CHECK(result.exactIdentified == 1 && result.vendorFamilyOnly == 1 &&
                  result.unknown == 1,
              "detection ginati: exact/vendor-family/unknown alag alag");
    }

    std::printf("\n%d passed, %d failed\n", passes, failures);
    std::printf(failures ? "STAGE 4+5+9 TESTS FAILED\n" : "ALL STAGE 4+5+9 TESTS PASSED\n");
    return failures ? 1 : 0;
}
