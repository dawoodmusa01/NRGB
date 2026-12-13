// Backend tests: custom gradient frames, backend profiles, vendor
// classification and honest support statuses. A fake AURA controller
// records packets; these prove packet shape and refusal behaviour
// without hardware, never real fan colour.
#include "urgb/aura_driver.hpp"
#include "urgb/backend_info.hpp"
#include "urgb/backend_profiles.hpp"
#include "urgb/effects.hpp"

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
        info.path = "fake-aura";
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

static DeviceRecord auraRecord() {
    DeviceRecord d;
    d.id = "asus-aura-0b05-19af";
    d.manufacturer = "ASUS";
    d.model = "AURA LED Controller";
    d.category = "motherboard";
    d.connection = "usb-hid";
    d.vid = 0x0B05;
    d.pid = 0x19AF;
    d.status = CompatibilityStatus::PartiallySupported;
    for (const auto& e : auraEffects()) d.effects.push_back(e.name);
    d.effects.push_back("custom");
    d.brightnessSupport = true;
    d.speedSupport = true;
    d.saveRestoreSupport = true;
    d.present = true;
    return d;
}

static AuraProbeResult fakeProbe() {
    AuraProbeResult p;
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
        auto frame = auraCustomGradientFrame(
            {{255, 0, 0}, {0, 0, 255}}, 60, 100);
        CHECK(frame.size() == 60 && frame.front().r == 255 &&
                  frame.front().b == 0 && frame.back().r == 0 &&
                  frame.back().b == 255,
              "custom gradient endpoints are the stops");
        auto half = auraCustomGradientFrame(
            {{200, 100, 0}, {0, 100, 200}}, 3, 50);
        CHECK(half.size() == 3 && half[0].r == 100 && half[1].r == 50 &&
                  half[1].g == 50 && half[1].b == 50 &&
                  half[2].b == 100,
              "custom gradient midpoint and brightness scale");
        CHECK(auraCustomGradientFrame({{1, 2, 3}}, 60, 100).empty() &&
                  auraCustomGradientFrame(
                      std::vector<RgbColor>(9, {1, 2, 3}), 60, 100)
                      .empty() &&
                  auraCustomGradientFrame({{1, 2, 3}, {4, 5, 6}}, 0, 100)
                      .empty(),
              "custom gradient refuses bad stops or LED count");
    }

    // --- custom apply through the driver (fake controller) ---
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb2"});
        EffectSettings s;
        s.effect = "custom";
        s.customStops = {{255, 0, 0}, {0, 0, 255}};
        s.brightness = 80;
        std::string err;
        bool ok = driver.apply(auraRecord(), s, err);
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

        // Same stops again: duplicate suppression, no new packets.
        size_t before = w.size();
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == before,
              "custom duplicate apply suppressed");
        // Different stops must not be suppressed by the signature.
        s.customStops = {{0, 255, 0}, {0, 0, 255}};
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() > before,
              "custom changed stops are sent, not suppressed");
    }

    // Custom with onboard selected but 0 onboard LEDs: onboard is
    // skipped, the header still gets its frame (existing fix).
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"onboard", "argb1"});
        EffectSettings s;
        s.effect = "custom";
        s.customStops = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
        std::string err;
        bool ok = driver.apply(auraRecord(), s, err);
        const auto& w = transport->session->writes;
        bool onlyHeader = ok && w.size() == 5;
        for (size_t i = 2; i < w.size(); ++i)
            if ((w[i][2] & 0x7F) != 0) onlyHeader = false;
        CHECK(onlyHeader, "custom skips empty onboard zone");
    }

    // Bad stops refuse before any packet; validateSettings agrees.
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "custom";
        s.customStops = {{255, 0, 0}};
        std::string err;
        CHECK(!driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.empty(),
              "custom with one stop sends nothing");
        EffectSettings checked = s;
        CHECK(!validateSettings(auraRecord(), checked, err),
              "validateSettings refuses one-stop custom");
        checked.customStops = {{255, 0, 0}, {0, 0, 255}};
        CHECK(validateSettings(auraRecord(), checked, err),
              "validateSettings accepts two-stop custom");
    }

    // No probed controller: a profile's settings refuse with no
    // packets (the backend gate refuses even earlier; this is the
    // driver-level backstop profile-apply relies on).
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);  // no probe adopted
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "custom";
        s.customStops = {{255, 0, 0}, {0, 0, 255}};
        std::string err;
        CHECK(!driver.apply(auraRecord(), s, err) &&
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
                  vendors[0].status == "partially-supported" &&
                  vendors[0].note.find("0B05:19AF") != std::string::npos &&
                  vendors[1].status == "detected-only" &&
                  vendors[2].status == "detected-only" &&
                  vendors[3].status == "detected-only" &&
                  vendors[4].name == "Colorful" &&
                  vendors[4].status == "unknown";
        CHECK(ok, "vendors array statuses are honest");
        CHECK(std::string(rgb12vStatusText()) == "detected-only",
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
        bool ok = corsair && corsair->status == "compatible" &&
                  corsair->note.find("iCUE") != std::string::npos &&
                  corsair->note.find("physical test") !=
                      std::string::npos &&
                  corsair->note.find("no RAM command") !=
                      std::string::npos;
        for (const char* brand :
             {"G.SKILL", "Kingston", "ADATA", "TEAMGROUP", "GeIL",
              "Patriot"}) {
            const auto* row = find(brand);
            ok = ok && row && row->status == "detected-only";
        }
        for (const char* brand : {"Crucial", "KLEVV", "Other"}) {
            const auto* row = find(brand);
            ok = ok && row && row->status == "unsupported";
        }
        CHECK(ok, "ramBrands statuses and Corsair iCUE note");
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
        bad.name = std::string(41, 'x');
        CHECK(!store.save(bad, err), "profiles: 41-char name refused");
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
        CHECK(std::string(backendProtocolVersion()) == "1.0",
              "protocol: version reported as 1.0");
        const auto ops = backendOperations();
        for (const char* name :
             {"ping", "detect", "getCapabilities", "getDevices",
              "getEffects", "apply", "restore", "getStatus",
              "getConflicts", "releaseOwnership"})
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
              "releaseOwnership", "profile-list"})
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

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
