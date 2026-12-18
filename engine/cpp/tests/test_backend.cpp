// Backend tests: custom gradient frames, backend profiles, vendor
// classification and honest support statuses. A fake motherboard lighting controller
// records packets; these prove packet shape and refusal behaviour
// without hardware, never real fan colour.
#include "urgb/board_lighting_driver.hpp"
#include "urgb/backend_info.hpp"
#include "urgb/backend_profiles.hpp"
#include "urgb/conflict.hpp"
#include "urgb/effects.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

static int checks = 0;
static int failures = 0;
#define CHECK(cond, name) do { \
    ++checks; \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;
namespace fs = std::filesystem;

struct FakeSession : IHidSession {
    std::vector<std::vector<uint8_t>> writes;
    bool writeReport(const std::vector<uint8_t>& r, std::string&) override {
        writes.push_back(r);
        return true;
    }
    bool readReport(std::vector<uint8_t>&, int, std::string&) override {
        return false;
    }
    bool setFeature(const std::vector<uint8_t>&, std::string&) override {
        return true;
    }
    bool getFeature(uint8_t, size_t, std::vector<uint8_t>& r,
                    std::string&) override {
        r.clear();
        return true;
    }
};

struct FakeTransport : IHidTransport {
    std::shared_ptr<FakeSession> session = std::make_shared<FakeSession>();
    std::vector<HidDeviceInfo> enumerate() override {
        HidDeviceInfo info;
        info.path = "fake-motherboard lighting";
        info.vid = 0x0B05;
        info.pid = 0x19AF;
        info.usagePage = 0xFF72;
        info.usage = 0x00A1;
        return {info};
    }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                      std::string&) override {
        struct View : IHidSession {
            FakeSession* inner;
            bool writeReport(const std::vector<uint8_t>& r,
                             std::string& e) override {
                return inner->writeReport(r, e);
            }
            bool readReport(std::vector<uint8_t>& r, int t,
                            std::string& e) override {
                return inner->readReport(r, t, e);
            }
            bool setFeature(const std::vector<uint8_t>& r,
                            std::string& e) override {
                return inner->setFeature(r, e);
            }
            bool getFeature(uint8_t id, size_t s,
                            std::vector<uint8_t>& r,
                            std::string& e) override {
                return inner->getFeature(id, s, r, e);
            }
        };
        auto view = std::make_unique<View>();
        view->inner = session.get();
        return view;
    }
};

static DeviceRecord boardLightingRecord() {
    DeviceRecord d;
    d.id = "asus-board-lighting-0b05-19af";
    d.manufacturer = "ASUS";
    d.model = "motherboard LED controller";
    d.category = "motherboard";
    d.connection = "usb-hid";
    d.vid = 0x0B05;
    d.pid = 0x19AF;
    d.status = CompatibilityStatus::PartiallySupported;
    for (const auto& e : boardLightingEffects()) d.effects.push_back(e.name);
    d.effects.push_back("custom");
    d.effects.push_back("custom-rainbow");
    d.effects.push_back("multi-colour");
    d.brightnessSupport = true;
    d.speedSupport = true;
    d.saveRestoreSupport = true;
    d.present = true;
    return d;
}

static BoardLightingProbeResult fakeProbe() {
    BoardLightingProbeResult p;
    p.present = true;
    p.discovered = true;
    p.firmware = "AULA3-AR32-0309";
    p.argbChannels = 3;
    p.rgbHeaders = 1;
    p.mainboardLeds = 0;
    p.headerMaxLeds = {120, 120, 120};
    p.headerConfiguredLeds = {60, 60, 60};
    return p;
}

int main() {
    // --- custom gradient frame builder ---
    {
        auto frame = boardLightingCustomGradientFrame(
            {{255, 0, 0}, {0, 0, 255}}, 60, 100);
        CHECK(frame.size() == 60 && frame.front().r == 255 &&
                  frame.front().b == 0 && frame.back().r == 0 &&
                  frame.back().b == 255,
              "custom gradient endpoints are the stops");
        // v1.1.0: gradient interpolation is HSV shortest-hue, so the
        // midpoint stays saturated instead of the old RGB-lerp grey
        // (50,50,50). Endpoints and brightness scale are unchanged.
        auto half = boardLightingCustomGradientFrame(
            {{200, 100, 0}, {0, 100, 200}}, 3, 50);
        int midMax = std::max({half[1].r, half[1].g, half[1].b});
        int midMin = std::min({half[1].r, half[1].g, half[1].b});
        CHECK(half.size() == 3 && half[0].r == 100 &&
                  half[2].b == 100 && midMax - midMin > 40,
              "custom gradient HSV midpoint stays saturated");
        CHECK(boardLightingCustomGradientFrame({{1, 2, 3}}, 60, 100).empty() &&
                  boardLightingCustomGradientFrame(
                      std::vector<RgbColor>(9, {1, 2, 3}), 60, 100)
                      .empty() &&
                  boardLightingCustomGradientFrame({{1, 2, 3}, {4, 5, 6}}, 0, 100)
                      .empty(),
              "custom gradient refuses bad stops or LED count");
    }

    // --- custom apply through the driver (fake controller) ---
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb2"});
        EffectSettings s;
        s.effect = "custom";
        s.customStops = {{255, 0, 0}, {0, 0, 255}};
        s.brightness = 80;
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        // Gen1 + EC35 direct on Header 2's AR32 channel 1, then
        // 60 LEDs in 3 EC40 packets on direct channel 1, apply
        // bit 0x80 on the final packet only, no EC36, no EC3F.
        bool shape = ok && w.size() == 5 && w[0][1] == 0x52 &&
                     w[1][1] == 0x35 && w[1][2] == 1 && w[1][5] == 0xFF &&
                     w[2][1] == 0x40 && w[2][2] == 1 && w[2][3] == 0 &&
                     w[2][4] == 20 && w[3][2] == 1 && w[3][3] == 20 &&
                     w[4][2] == (1 | 0x80) && w[4][3] == 40 &&
                     w[4][4] == 20;
        // First LED red at 80% (204), last LED blue at 80%.
        bool colours = shape && w[2][5] == 204 && w[2][7] == 0 &&
                       w[4][5 + 19 * 3] == 0 && w[4][7 + 19 * 3] == 204;
        bool clean = true;
        for (const auto& p : w)
            if (p[1] == 0x36 || p[1] == 0x3F) clean = false;
        CHECK(shape && colours && clean,
              "custom apply: direct gradient on selected channel only");

        // Same stops again: always writes (external changes must
        // never leave a false Synced).
        size_t before = w.size();
        CHECK(driver.apply(boardLightingRecord(), s, err) &&
                  transport->session->writes.size() > before,
              "custom duplicate apply writes again");
        // Different stops must not be suppressed by the signature.
        s.customStops = {{0, 255, 0}, {0, 0, 255}};
        CHECK(driver.apply(boardLightingRecord(), s, err) &&
                  transport->session->writes.size() > before,
              "custom changed stops are sent, not suppressed");
    }

    // Custom with onboard selected but 0 onboard LEDs: onboard is
    // skipped, the header still gets its frame (existing fix).
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"onboard", "argb1"});
        EffectSettings s;
        s.effect = "custom";
        s.customStops = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        bool onlyHeader = ok && w.size() == 5;
        for (size_t i = 2; i < w.size(); ++i)
            if ((w[i][2] & 0x7F) != 0) onlyHeader = false;
        CHECK(onlyHeader, "custom skips empty onboard zone");
    }

    // Bad stops refuse before any packet; validateSettings agrees.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "custom";
        s.customStops = {{255, 0, 0}};
        std::string err;
        CHECK(!driver.apply(boardLightingRecord(), s, err) &&
                  transport->session->writes.empty(),
              "custom with one stop sends nothing");
        EffectSettings checked = s;
        CHECK(!validateSettings(boardLightingRecord(), checked, err),
              "validateSettings refuses one-stop custom");
        checked.customStops = {{255, 0, 0}, {0, 0, 255}};
        CHECK(validateSettings(boardLightingRecord(), checked, err),
              "validateSettings accepts two-stop custom");
    }

    // No probed controller: a profile's settings refuse with no
    // packets (the backend gate refuses even earlier; this is the
    // driver-level backstop profile-apply relies on).
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);  // no probe adopted
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "custom";
        s.customStops = {{255, 0, 0}, {0, 0, 255}};
        std::string err;
        CHECK(!driver.apply(boardLightingRecord(), s, err) &&
                  transport->session->writes.empty(),
              "profile settings refuse without probed controller");
    }

    // --- vendor classification ---
    CHECK(classifyMotherboardVendor("ASUSTeK COMPUTER INC.",
                                    "TUF GAMING B850M-E WIFI") == "ASUS",
          "vendor: ASUSTeK is ASUS");
    CHECK(classifyMotherboardVendor("Micro-Star International Co., Ltd.",
                                    "MAG B650 TOMAHAWK") == "MSI",
          "vendor: Micro-Star is MSI");
    CHECK(classifyMotherboardVendor("Gigabyte Technology Co., Ltd.",
                                    "B650 AORUS ELITE") == "Gigabyte",
          "vendor: Gigabyte");
    CHECK(classifyMotherboardVendor("", "B650E AORUS MASTER") ==
              "Gigabyte",
          "vendor: AORUS model is Gigabyte");
    CHECK(classifyMotherboardVendor("ASRock", "B650M Pro RS") ==
              "ASRock",
          "vendor: ASRock");
    CHECK(classifyMotherboardVendor("COLORFUL", "CVN B650M") ==
              "Colorful",
          "vendor: Colorful");
    CHECK(classifyMotherboardVendor("Some OEM", "Board 123") == "Other",
          "vendor: unlisted maker is Other");
    CHECK(classifyMotherboardVendor("", "") == "Unknown" &&
              classifyMotherboardVendor("To be filled by O.E.M.",
                                        "Default string") == "Unknown",
          "vendor: placeholders are Unknown");

    // --- vendor / RAM / 12V honest statuses ---
    {
        auto vendors = motherboardVendorSupport();
        bool ok = vendors.size() == 5 && vendors[0].name == "ASUS" &&
                  vendors[0].status == "VERIFIED" &&
                  vendors[0].note.find("0B05:19AF") != std::string::npos &&
                  vendors[1].status == "EXPERIMENTAL" &&
                  vendors[2].status == "EXPERIMENTAL" &&
                  vendors[3].status == "EXPERIMENTAL" &&
                  vendors[4].name == "Colorful" &&
                  vendors[4].status == "NOT VERIFIED";
        CHECK(ok, "vendors array statuses are honest");
        CHECK(std::string(rgb12vStatusText()) == "DETECTED ONLY",
              "12V status is detected-only");
    }
    {
        auto rows = ramBrandSupport();
        auto find = [&](const char* brand) -> const RamBrandSupportInfo* {
            for (const auto& r : rows)
                if (r.brand == brand) return &r;
            return nullptr;
        };
        const auto* corsair = find("CORSAIR");
        bool ok = corsair && corsair->status == "COMPATIBLE" &&
                  corsair->note.find("vendor peripheral lighting service") != std::string::npos &&
                  corsair->note.find("physical test") !=
                      std::string::npos &&
                  corsair->note.find("no RAM command") !=
                      std::string::npos;
        for (const char* brand :
             {"G.SKILL", "Kingston", "ADATA", "TEAMGROUP", "GeIL",
              "Patriot"}) {
            const auto* row = find(brand);
            ok = ok && row && row->status == "DETECTED ONLY";
        }
        for (const char* brand : {"Crucial", "KLEVV", "Other"}) {
            const auto* row = find(brand);
            ok = ok && row && row->status == "UNSUPPORTED";
        }
        CHECK(ok, "ramBrands statuses and vendor peripheral lighting service note");
    }

    // --- backend profiles ---
    {
        fs::path dir = fs::temp_directory_path() / "nrgb-backend-test";
        std::error_code ec;
        fs::remove_all(dir, ec);
        BackendProfileStore store(dir);
        std::string err;
        std::vector<BackendProfile> listed;
        CHECK(store.list(listed, err) && listed.empty(),
              "profiles: missing file is honest empty list");

        BackendProfile p;
        p.name = "Gaming";
        p.channels = {"argb1", "argb2"};
        p.effect = "custom";
        p.color = {255, 0, 0};
        p.colors = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
        p.brightness = 80;
        p.speed = 55;
        CHECK(store.save(p, err), "profiles: custom profile saves");
        BackendProfile loaded;
        CHECK(store.load("Gaming", loaded, err) &&
                  loaded.channels.size() == 2 &&
                  loaded.effect == "custom" &&
                  loaded.colors.size() == 3 &&
                  loaded.colors[1].g == 255 && loaded.brightness == 80 &&
                  loaded.speed == 55,
              "profiles: save/load roundtrip keeps stops");

        BackendProfile q;
        q.name = "Calm";
        q.channels = {"onboard"};
        q.effect = "static";
        q.color = {0, 128, 255};
        CHECK(store.save(q, err) && store.list(listed, err) &&
                  listed.size() == 2 && listed[0].name == "Calm",
              "profiles: list sorted by name");
        // Overwrite same name replaces, never duplicates.
        q.brightness = 40;
        CHECK(store.save(q, err) && store.list(listed, err) &&
                  listed.size() == 2 &&
                  store.load("Calm", loaded, err) &&
                  loaded.brightness == 40,
              "profiles: same name overwrites");

        CHECK(store.remove("Calm", err) &&
                  !store.load("Calm", loaded, err) &&
                  !store.remove("Calm", err),
              "profiles: delete, then missing is an error");

        // Name validation: traversal and bad shapes refuse.
        BackendProfile bad = p;
        bad.name = "../evil";
        CHECK(!store.save(bad, err), "profiles: traversal name refused");
        bad.name = std::string(81, 'x');
        CHECK(!store.save(bad, err), "profiles: 81-char name refused");
        bad.name = "ok";
        bad.effect = "not-an-effect";
        CHECK(!store.save(bad, err), "profiles: unknown effect refused");
        bad.effect = "custom";
        bad.colors = {{1, 2, 3}};
        CHECK(!store.save(bad, err),
              "profiles: custom needs 2..8 stops");
        bad.colors = {{1, 2, 3}, {4, 5, 6}};
        bad.channels = {"argb99x"};
        CHECK(!store.save(bad, err), "profiles: bad channel refused");

        // Corrupt file: clear error, and save changes nothing.
        {
            std::ofstream out(store.filePath(), std::ios::binary);
            out << "{not json";
        }
        CHECK(!store.list(listed, err) && !err.empty() &&
                  !store.save(p, err),
              "profiles: corrupt file errors, no fake success");
        std::ifstream in(store.filePath());
        std::string content((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
        CHECK(content == "{not json",
              "profiles: corrupt file left untouched");
        fs::remove_all(dir, ec);
    }

    // --- explicit controllable capability (0.14.2) ---
    {
        using V = std::vector<std::string>;
        CHECK(controllableChannelsFor(true, false, false, 0, 3) ==
                  V({"argb1", "argb2", "argb3"}),
              "capability: onboard 0 + 3 headers controllable");
        CHECK(controllableChannelsFor(true, false, false, 12, 3) ==
                  V({"onboard", "argb1", "argb2", "argb3"}),
              "capability: onboard listed when LEDs counted");
        CHECK(controllableChannelsFor(true, true, false, 12, 3).empty(),
              "capability: safe mode lists nothing");
        CHECK(controllableChannelsFor(true, false, true, 12, 3).empty(),
              "capability: halted lists nothing");
        CHECK(controllableChannelsFor(false, false, false, 12, 3).empty(),
              "capability: unverified probe lists nothing");
    }

    // --- protocol operations (v1.0.0) ---
    {
        // v1.1.0: protocol 1.1 adds saturation/illumination fields
        // and the stream-stop operation (additive only).
        CHECK(std::string(backendProtocolVersion()) == "1.1",
              "protocol: version reported as 1.1");
        const auto ops = backendOperations();
        for (const char* name :
             {"ping", "detect", "getCapabilities", "getDevices",
              "getEffects", "apply", "restore", "getStatus",
              "getConflicts", "releaseOwnership", "stream-stop",
              "getDiagnostics"})
            CHECK(isBackendOperation(name),
                  (std::string("protocol: operation listed: ") + name)
                      .c_str());
        CHECK(!isBackendOperation("shutdown") &&
                  !isBackendOperation(""),
              "protocol: unknown operations refused");
        CHECK(backendOperationWritesLighting("apply") &&
                  backendOperationWritesLighting("restore") &&
                  backendOperationWritesLighting("custom-apply") &&
                  backendOperationWritesLighting("profile-apply"),
              "protocol: lighting writes classified as writes");
        for (const char* name :
             {"ping", "detect", "getCapabilities", "getDevices",
              "getEffects", "getStatus", "getConflicts",
              "releaseOwnership", "profile-list", "stream-stop",
              "getDiagnostics"})
            CHECK(!backendOperationWritesLighting(name),
                  (std::string("protocol: read/release op sends no "
                               "lighting command: ") +
                   name)
                      .c_str());
        // No duplicate operation names.
        bool dup = false;
        for (size_t i = 0; i < ops.size(); ++i)
            for (size_t j = i + 1; j < ops.size(); ++j)
                if (ops[i] == ops[j]) dup = true;
        CHECK(!dup, "protocol: operation names are unique");
    }

    // --- professional pass: profiles/conflict/ownership/logger ---
    {
        fs::path dir = fs::temp_directory_path() / "nrgb-backend-test2";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        BackendProfileStore store(dir);
        std::string err;
        std::vector<BackendProfile> listed;
        // Huge percent in file: clean corrupt error, no UB cast.
        {
            std::ofstream out(store.filePath(), std::ios::binary);
            out << R"({"profiles":[{"name":"X","channels":["argb1"],)"
                   R"("effect":"rainbow","brightness":1e20}]})";
        }
        CHECK(!store.list(listed, err) && !err.empty(),
              "profiles: huge percent is corrupt, not UB");
        // Oversized file refused without loading it.
        {
            std::ofstream out(store.filePath(), std::ios::binary);
            out << std::string(1024 * 1024 + 1, ' ');
        }
        CHECK(!store.list(listed, err),
              "profiles: oversized file refused");
        fs::remove_all(dir, ec);

        // Conflict matching: full path identifies the process,
        // duplicates collapse to one match.
        auto matches = matchVendorProcesses(
            {"C:\\Program Files\\ASUS\\motherboard-lighting.exe",
             "motherboard-lighting.exe", "motherboard-lighting", "explorer.exe"});
        CHECK(matches.size() == 1 &&
                  matches[0].application == "Motherboard Lighting Service",
              "conflict: path basename matches, duplicates collapse");
        CHECK(!isExclusiveAccessErrorText(
                  "CreateFile(HID) failed, Win32 error "
                  "999999999999999999999"),
              "conflict: huge error code cannot overflow");
        CHECK(isExclusiveAccessErrorText(
                  "CreateFile(HID) failed, Win32 error 32"),
              "conflict: sharing violation still exclusive evidence");

        // Ownership: RAM/SMBus refusal is case-insensitive.
        OwnershipManager ownership;
        DeviceRecord ram;
        ram.id = "ram-x";
        ram.category = "RAM";
        ram.connection = "SMBus";
        ram.status = CompatibilityStatus::Verified;
        ram.present = true;
        ownership.registerDevice(ram);
        std::string reason;
        CHECK(!ownership.select("ram-x", reason) &&
                  !ownership.mayWrite("ram-x"),
              "ownership: RAM/SMBus refused regardless of casing");

        // Logger: line bounded + control characters sanitised.
        Logger logger;
        std::string big(10000, 'a');
        logger.error("test", big + "\x1b[31mred\nforged");
        std::string line = logger.lastLine();
        CHECK(line.size() < 4200 &&
                  line.find("...[truncated]") != std::string::npos &&
                  line.find('\x1b') == std::string::npos &&
                  line.find('\n') == std::string::npos,
              "logger: long line truncated, controls sanitised");
    }

    // --- audit 1.0.1: phantom zones / fake success / unsafe writes ---
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        CHECK(driver.channels().empty() &&
                  driver.selectedChannels().empty(),
              "audit: no phantom onboard channel or default selection");
        driver.adoptProbeResult(fakeProbe());  // 3 headers, 0 onboard
        auto chans = driver.channels();
        CHECK(chans.size() == 3 && chans[0].key == "argb1",
              "audit: 0 onboard LEDs lists only the 3 ARGB headers");
        std::string err;
        EffectSettings s;
        s.effect = "static";
        s.color = {255, 0, 0};
        CHECK(!driver.apply(boardLightingRecord(), s, err) &&
                  transport->session->writes.empty(),
              "audit: apply with nothing selected sends nothing");
        // Onboard appears only when LEDs were actually counted.
        BoardLightingProbeResult withOnboard = fakeProbe();
        withOnboard.mainboardLeds = 5;
        driver.adoptProbeResult(withOnboard);
        chans = driver.channels();
        CHECK(chans.size() == 4 && chans[0].key == "onboard",
              "audit: onboard listed when mainboard LEDs counted");
        // Packet builders refuse out-of-range / aliasing channels.
        CHECK(boardLightingModePacket(-1, 0x01).empty() &&
                  boardLightingModePacket(5, 0x01).empty() &&
                  boardLightingModePacket(4, 0x01).size() == 65,
              "audit: mode packet channel range-checked");
        CHECK(boardLightingDirectChannel("argb5") == -1 &&
                  boardLightingDirectChannel("argb4") == 3,
              "audit: argb5 cannot alias onboard direct channel");
        CHECK(boardLightingEffectChannel(fakeProbe(), "argb4") == -1 &&
                  boardLightingEffectChannel(fakeProbe(), "argb3") == 2,
              "audit: unprobed header has no effect channel");
        // EC36 mask overflow (16 onboard LEDs push header 1 to
        // bit 16): refuse before opening the device, no writes,
        // never a silent skip reported as success.
        BoardLightingProbeResult full = fakeProbe();
        full.mainboardLeds = 16;
        driver.adoptProbeResult(full);
        driver.setSelectedChannels({"argb1"});
        transport->session->writes.clear();
        CHECK(!driver.apply(boardLightingRecord(), s, err) &&
                  transport->session->writes.empty(),
              "audit: EC36 slot beyond mask refused, nothing sent");
        // Implausible topology lists no controllable channels.
        CHECK(controllableChannelsFor(true, false, false, 0, 99).empty() &&
                  controllableChannelsFor(true, false, false, 99, 3).empty() &&
                  controllableChannelsFor(true, false, false, -1, 3).empty(),
              "audit: implausible topology is not controllable");
    }

    // --- bug 1: rainbow brightness (owner-verified 2026-12-13) ---
    // EC35 has no brightness byte and firmware rainbow ignores the
    // EC36 colour slot, so brightness never reached the wire.
    // v1.1.0: rainbow is rendered in software and streamed at every
    // brightness (the v1.0.1 one-shot dimmed frame froze the effect
    // and made every multi-colour mode identical). The frame is
    // tiled per fan (12-LED period) so each fan shows the whole
    // spectrum instead of one 60-LED gradient slice.
    {
        auto frame = boardLightingRainbowFrame(60, 100);
        CHECK(frame.size() == 60 && frame[0].r == 255 &&
                  frame[0].g == 0 && frame[0].b == 0 &&
                  frame[12].r == 255 && frame[12].g == 0 &&
                  frame[24].r == 255 && frame[6].b > 200 &&
                  frame[3].g > 200,
              "rainbow frame: spectrum tiled per fan");
        auto half = boardLightingRainbowFrame(60, 50);
        bool scaled = half.size() == 60 && half[0].r == 128;
        for (size_t i = 0; i < half.size(); ++i)
            if (half[i].r > 128 || half[i].g > 128 || half[i].b > 128)
                scaled = false;
        CHECK(scaled, "rainbow frame: every LED scaled by brightness");
        auto dark = boardLightingRainbowFrame(60, 0);
        bool black = dark.size() == 60;
        for (const auto& c : dark)
            if (c.r || c.g || c.b) black = false;
        CHECK(black && boardLightingRainbowFrame(0, 50).empty() &&
                  boardLightingRainbowFrame(256, 50).empty(),
              "rainbow frame: 0% is black, bad LED count refused");
        // Music is firmware-only with no scalable colour slot, so
        // brightness honestly does not apply there either.
        bool capsAll = !boardLightingEffectCapabilities("off").brightnessApplies &&
                       !boardLightingEffectCapabilities("music").brightnessApplies;
        for (const auto& e : boardLightingEffects())
            if (std::string(e.name) != "off" &&
                std::string(e.name) != "music" &&
                !boardLightingEffectCapabilities(e.name).brightnessApplies)
                capsAll = false;
        CHECK(capsAll,
              "capability: brightness applies but off/music");
    }
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());  // 3 headers x 60 LEDs
        driver.setSelectedChannels({"argb1", "argb3"});
        EffectSettings s;
        s.effect = "rainbow";
        s.color = {0, 0, 0};  // black: signature must still see br
        s.brightness = 50;
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        bool wasStreaming = driver.streaming();
        driver.stopStreaming();
        const auto& w = transport->session->writes;
        // Gen1 + EC35 direct on AR32 channels 0 and 2, then 60 LEDs
        // per header in 3 EC40 packets each (first frame is written
        // synchronously); no EC36, no EC3F, no firmware mode 0x05.
        bool shape = ok && wasStreaming && w.size() >= 9 &&
                     w[1][1] == 0x35 && w[1][2] == 0 &&
                     w[1][5] == 0xFF && w[2][1] == 0x35 &&
                     w[2][2] == 2 && w[2][5] == 0xFF;
        for (const auto& p : w) {
            if (p[1] == 0x36 || p[1] == 0x3F) shape = false;
            if (p[1] == 0x35 && p[5] == 0x05) shape = false;
        }
        // First LED of header 1: red at 50% = 128, not full 255.
        CHECK(shape && w[3][1] == 0x40 && w[3][5] == 128 &&
                  w[3][6] == 0 && w[3][7] == 0,
              "streamed rainbow: direct frames scaled, selected only");
        ok = driver.apply(boardLightingRecord(), s, err);
        uint64_t generation = driver.streamGeneration();
        size_t before = transport->session->writes.size();
        CHECK(ok && driver.streaming() &&
                  driver.apply(boardLightingRecord(), s, err) &&
                  driver.streaming(),
              "streamed rainbow: identical apply writes again");
        // Brightness change with a black user colour must restart
        // the stream with the new brightness, not be suppressed
        // (the old signature trap).
        generation = driver.streamGeneration();
        s.brightness = 80;
        ok = driver.apply(boardLightingRecord(), s, err);
        bool restarted = ok && driver.streaming() &&
                         driver.streamGeneration() != generation;
        driver.stopStreaming();
        bool saw204 = false;
        for (size_t i = before;
             i < transport->session->writes.size(); ++i) {
            const auto& p = transport->session->writes[i];
            if (p[1] == 0x40 && p[5] == 204) saw204 = true;
        }
        CHECK(restarted && saw204,
              "streamed rainbow: brightness change restarts (80% = 204)");
        // At 100 rainbow still streams (v1.1.0): firmware mode 0x05
        // cannot take speed/saturation/illumination, so the slider
        // would be fake there. Restore is the firmware-rainbow path.
        s.brightness = 100;
        before = transport->session->writes.size();
        ok = driver.apply(boardLightingRecord(), s, err);
        bool streamed100 = ok && driver.streaming();
        driver.stopStreaming();
        bool noFirmware = true;
        for (size_t i = before;
             i < transport->session->writes.size(); ++i) {
            const auto& p = transport->session->writes[i];
            if (p[1] == 0x35 && p[5] == 0x05) noFirmware = false;
            if (p[1] == 0x36 || p[1] == 0x3F) noFirmware = false;
        }
        CHECK(streamed100 && noFirmware,
              "rainbow at 100: streamed, no firmware mode byte");
    }

    // Every multi-colour animated mode streams its own renderer at
    // 40% (v1.1.0; the v1.0.1 static dimmed frame made them all
    // identical). Music is the honest exception: firmware-only, no
    // brightness claim. Off below 100 is still mode 0x00.
    {
        bool allStream = true;
        for (const auto& e : boardLightingEffects()) {
            if (e.usesColor || std::string(e.name) == "off" ||
                std::string(e.name) == "music")
                continue;
            auto transport = std::make_shared<FakeTransport>();
            BoardLightingDriver driver(transport);
            driver.adoptProbeResult(fakeProbe());
            driver.setSelectedChannels({"argb1"});
            EffectSettings s;
            s.effect = e.name;
            s.brightness = 40;
            std::string err;
            if (!driver.apply(boardLightingRecord(), s, err) ||
                !driver.streaming())
                allStream = false;
            driver.stopStreaming();
            const auto& w = transport->session->writes;
            // Gen1 + EC35 direct + EC40 frames; no EC36/EC3F, and
            // the firmware mode byte itself is never sent. Every
            // colour byte is brightness-scaled (<= 255*40% = 102).
            if (w.size() < 5 || w[1][1] != 0x35 || w[1][5] != 0xFF)
                allStream = false;
            for (const auto& p : w) {
                if (p[1] == 0x36 || p[1] == 0x3F) allStream = false;
                if (p[1] == 0x35 && p[5] == e.mode) allStream = false;
                if (p[1] == 0x40)
                    for (int b = 5; b < 5 + p[4] * 3; ++b)
                        if (p[b] > 102) allStream = false;
            }
        }
        CHECK(allStream,
              "streamed: every multi-colour effect renders scaled");
        // Music stays firmware (mode 0x0E + EC36 zero, no frame).
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb2"});
        EffectSettings s;
        s.effect = "music";
        s.brightness = 40;
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        CHECK(ok && !driver.streaming() && w.size() == 3 &&
                  w[1][1] == 0x35 && w[1][2] == 1 &&
                  w[1][5] == 0x0E && w[2][1] == 0x36,
              "music: firmware mode kept, no brightness claim");
        // Spectrum-cycle at 100 streams too (speed must be real).
        s.effect = "spectrum-cycle";
        s.brightness = 100;
        size_t before = w.size();
        ok = driver.apply(boardLightingRecord(), s, err);
        bool streamed = ok && driver.streaming();
        driver.stopStreaming();
        bool shape = streamed &&
                     transport->session->writes.size() > before + 4 &&
                     transport->session->writes[before + 1][5] == 0xFF;
        CHECK(shape, "spectrum-cycle at 100: streamed direct frames");
        // Off below 100 is still mode 0x00, never a direct frame,
        // and it stops any running stream.
        s.effect = "off";
        s.brightness = 40;
        before = transport->session->writes.size();
        ok = driver.apply(boardLightingRecord(), s, err);
        CHECK(ok && !driver.streaming() &&
                  transport->session->writes.size() == before + 3 &&
                  transport->session->writes[before + 1][5] == 0x00,
              "off at 40%: still EC35 mode 0x00, stream stopped");
    }

    // --- bug 2: off must send a real off command ---
    // Backend apply effect "off" = EC35 mode 0x00 (+ EC36 zero) on
    // exactly the selected channels. Restore is firmware rainbow
    // and is not off; the master toggle must use apply/off.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1", "argb2"});
        EffectSettings s;
        s.effect = "rainbow";
        s.brightness = 100;
        std::string err;
        CHECK(driver.apply(boardLightingRecord(), s, err) && driver.streaming(),
              "off test setup: rainbow streaming");
        size_t before = transport->session->writes.size();
        s.effect = "off";
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        // Gen1 + (EC35 0x00 + EC36 zero) x 2 selected headers;
        // unselected argb3 (channel 2) receives nothing.
        bool shape = ok && !driver.streaming() &&
                     w.size() >= before + 5 &&
                     w[w.size() - 4][1] == 0x35 &&
                     w[w.size() - 4][2] == 0 &&
                     w[w.size() - 4][5] == 0x00 &&
                     w[w.size() - 3][1] == 0x36 &&
                     w[w.size() - 2][1] == 0x35 &&
                     w[w.size() - 2][2] == 1 &&
                     w[w.size() - 2][5] == 0x00 &&
                     w[w.size() - 1][1] == 0x36;
        for (size_t i = w.size() - 5; i < w.size(); ++i) {
            if (w[i][1] == 0x40 || w[i][1] == 0x3F) shape = false;
            if (w[i][1] == 0x35 && w[i][2] == 2) shape = false;
            if (w[i][1] == 0x36)
                for (int b = 5; b < 65; ++b)
                    if (w[i][b] != 0) shape = false;
        }
        CHECK(shape,
              "off: EC35 mode 0x00 + zero colour, selected only");
        // Off also exits a direct/custom frame (EC35 0x00 again,
        // never a black-frame-only half state).
        driver.setSelectedChannels({"argb1"});
        s.effect = "custom";
        s.customStops = {{255, 0, 0}, {0, 0, 255}};
        CHECK(driver.apply(boardLightingRecord(), s, err),
              "off test setup: custom direct applied");
        before = transport->session->writes.size();
        s.effect = "off";
        ok = driver.apply(boardLightingRecord(), s, err);
        CHECK(ok && transport->session->writes.size() == before + 3 &&
                  transport->session->writes[before + 1][1] == 0x35 &&
                  transport->session->writes[before + 1][5] == 0x00,
              "off after direct: mode 0x00 exits direct streaming");
    }

    // --- bug 3: red must be red, not pink ---
    // Backend colour order is R,G,B in EC36 and EC40, brightness
    // scaling is uniform per channel (0 stays 0), and there is no
    // gamma/blending in the colour path: pure red #FF0000 must put
    // exactly one non-zero colour byte in the EC36 packet. (The
    // pink seen on hardware matches the UI's "Red" swatch value
    // #ff3b5c -- G=59, B=92 mixed in before the backend ever sees
    // it; that swatch is a frontend fix, not a channel-order swap.
    // Swapping order would turn verified colours wrong: red would
    // come out green.)
    {
        RgbColor parsed;
        CHECK(parseHexColor("#FF0000", parsed) && parsed.r == 255 &&
                  parsed.g == 0 && parsed.b == 0 &&
                  parseHexColor("#00FF00", parsed) && parsed.g == 255 &&
                  parsed.r == 0 && parsed.b == 0 &&
                  parseHexColor("#0000FF", parsed) && parsed.b == 255 &&
                  parsed.r == 0 && parsed.g == 0,
              "pure red/green/blue parse to single channels");
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "static";
        s.color = {255, 0, 0};
        s.brightness = 100;
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        // Gen1 + EC35 static + EC36 mask bit 0, slot 0 = FF 00 00,
        // every other colour byte in the packet zero.
        bool shape = ok && w.size() == 3 && w[2][1] == 0x36 &&
                     w[2][2] == 0 && w[2][3] == 1 && w[2][5] == 255 &&
                     w[2][6] == 0 && w[2][7] == 0;
        for (int b = 8; b < 65; ++b)
            if (w.size() == 3 && w[2][b] != 0) shape = false;
        CHECK(shape, "pure red static: only the red byte is non-zero");
        // Dimmed pure red: red scales, green/blue stay exactly 0
        // (no pink from scaling).
        s.brightness = 50;
        size_t before = w.size();
        ok = driver.apply(boardLightingRecord(), s, err);
        CHECK(ok && transport->session->writes.size() == before + 3 &&
                  transport->session->writes[before + 2][5] == 128 &&
                  transport->session->writes[before + 2][6] == 0 &&
                  transport->session->writes[before + 2][7] == 0,
              "dimmed pure red: 128,0,0 -- scaling adds no pink");
        // Direct frame pure red: every LED is R only, in R,G,B
        // byte order.
        s.effect = "direct";
        s.brightness = 100;
        before = transport->session->writes.size();
        ok = driver.apply(boardLightingRecord(), s, err);
        bool directRed = ok;
        for (size_t i = before; i < transport->session->writes.size();
             ++i) {
            const auto& p = transport->session->writes[i];
            if (p[1] != 0x40) continue;
            for (int led = 0; led < p[4]; ++led)
                if (p[5 + led * 3] != 255 || p[6 + led * 3] != 0 ||
                    p[7 + led * 3] != 0)
                    directRed = false;
        }
        CHECK(directRed, "pure red direct frame: R,G,B order, R only");
    }

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
