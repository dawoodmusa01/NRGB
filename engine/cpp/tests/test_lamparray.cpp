// N/RGB HID LampArray driver tests. Mock HID transport hai: asal
// hardware yahan kabhi nahi chalta, is liye status COMPATIBLE se
// aage nahi ja sakta. Mock descriptor wahi documented usages
// deta hai jo USB HID Lighting page (0x59) bayan karti hai, lekin
// report IDs jaan boojh kar ghair-mamooli hain (11..16) taake
// sabit ho driver number andaze se nahi leta.
#include "urgb/lamparray_driver.hpp"

#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>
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

namespace la = lamparray;
namespace {

HidField field(uint16_t usage, uint8_t reportId, uint16_t bitSize = 8) {
    HidField f;
    f.usagePage = la::kUsagePage;
    f.usage = usage;
    f.reportId = reportId;
    f.bitSize = bitSize;
    f.reportCount = 1;
    f.logicalMax = bitSize >= 32 ? 2147483647 : (1 << bitSize) - 1;
    return f;
}

struct LampSpec {
    uint32_t red = 255, green = 255, blue = 255, intensity = 255;
    bool programmable = true;
};

// Mock session: fields ko report buffer mein asal bytes ki tarah
// pack karta hai (har field ka apna offset), taake driver ka
// set/getFieldValue raasta sach mein azmaya jaye.
struct MockSession : IHidSession {
    std::vector<HidField> fields;
    std::map<std::pair<int, int>, size_t> offsets;  // (report,usage)
    std::vector<LampSpec> lamps;
    uint32_t requestedLamp = 0;
    bool wrongLamp = false;
    bool failRangeSet = false;
    std::vector<std::vector<uint8_t>> sentFeatures;
    std::vector<uint32_t> autonomousWrites;

    explicit MockSession(bool withAutonomous = true,
                         bool withRange = true) {
        fields = {
            field(la::kUsageLampCount, 11, 16),
            field(la::kUsageLampArrayKind, 11, 32),
            field(la::kUsageMinUpdateInterval, 11, 32),
            field(la::kUsageLampId, 12, 16),
            field(la::kUsageLampId, 13, 16),
            field(la::kUsageRedLevelCount, 13),
            field(la::kUsageGreenLevelCount, 13),
            field(la::kUsageBlueLevelCount, 13),
            field(la::kUsageIntensityLevelCount, 13),
            field(la::kUsageIsProgrammable, 13),
            // Multi-update report bhi LampId rakhta hai; request
            // report ki pehchan is se alag honi chahiye.
            field(la::kUsageLampId, 14, 16),
            field(la::kUsageRedChannel, 14),
        };
        if (withRange) {
            fields.push_back(field(la::kUsageUpdateFlags, 15));
            fields.push_back(field(la::kUsageLampIdStart, 15, 16));
            fields.push_back(field(la::kUsageLampIdEnd, 15, 16));
            fields.push_back(field(la::kUsageRedChannel, 15));
            fields.push_back(field(la::kUsageGreenChannel, 15));
            fields.push_back(field(la::kUsageBlueChannel, 15));
            fields.push_back(field(la::kUsageIntensityChannel, 15));
        }
        if (withAutonomous)
            fields.push_back(field(la::kUsageAutonomousMode, 16));
        std::map<int, size_t> next;
        for (const auto& f : fields) {
            size_t& at = next[f.reportId];
            if (at == 0) at = 1;  // report ID byte
            offsets[{f.reportId, f.usage}] = at;
            at += (f.bitSize + 7) / 8;
        }
    }
    size_t offsetOf(const HidField& f) const {
        return offsets.at({f.reportId, f.usage});
    }
    uint32_t decode(const std::vector<uint8_t>& report, int reportId,
                    uint16_t usage) const {
        for (const auto& f : fields)
            if (f.reportId == reportId && f.usage == usage) {
                uint32_t value = 0;
                size_t at = offsetOf(f);
                for (int i = (f.bitSize + 7) / 8 - 1; i >= 0; --i)
                    value = (value << 8) | report[at + (size_t)i];
                return value;
            }
        return 0xFFFFFFFFu;
    }
    bool writeReport(const std::vector<uint8_t>&, std::string&) override {
        return false;
    }
    bool readReport(std::vector<uint8_t>&, int, std::string&) override {
        return false;
    }
    std::vector<HidField> featureFields() override { return fields; }
    bool setFieldValue(std::vector<uint8_t>& report, const HidField& f,
                       uint32_t value, std::string& error) override {
        if (report.empty() || report[0] != f.reportId) {
            error = "mock: report id mismatch";
            return false;
        }
        size_t at = offsetOf(f);
        for (int i = 0; i < (f.bitSize + 7) / 8; ++i)
            report[at + (size_t)i] = (uint8_t)(value >> (8 * i));
        return true;
    }
    bool getFieldValue(const std::vector<uint8_t>& report,
                       const HidField& f, uint32_t& value,
                       std::string& error) override {
        if (report.empty() || report[0] != f.reportId) {
            error = "mock: report id mismatch";
            return false;
        }
        value = decode(report, f.reportId, f.usage);
        return true;
    }
    bool setFeature(const std::vector<uint8_t>& report,
                    std::string& error) override {
        sentFeatures.push_back(report);
        if (report[0] == 12) {
            requestedLamp = decode(report, 12, la::kUsageLampId);
        } else if (report[0] == 15 && failRangeSet) {
            error = "mock: range set failed";
            return false;
        } else if (report[0] == 16) {
            autonomousWrites.push_back(
                decode(report, 16, la::kUsageAutonomousMode));
        }
        return true;
    }
    bool getFeature(uint8_t reportId, size_t size,
                    std::vector<uint8_t>& report,
                    std::string& error) override {
        report.assign(size, 0);
        report[0] = reportId;
        auto put = [&](uint16_t usage, uint32_t value) {
            for (const auto& f : fields)
                if (f.reportId == reportId && f.usage == usage) {
                    std::string ignored;
                    setFieldValue(report, f, value, ignored);
                }
        };
        if (reportId == 11) {
            put(la::kUsageLampCount, (uint32_t)lamps.size());
            put(la::kUsageLampArrayKind, 1);  // keyboard
            put(la::kUsageMinUpdateInterval, 1000);
            return true;
        }
        if (reportId == 13) {
            uint32_t lamp = wrongLamp ? requestedLamp + 1
                                      : requestedLamp;
            if (requestedLamp >= lamps.size()) {
                error = "mock: lamp out of range";
                return false;
            }
            const LampSpec& spec = lamps[requestedLamp];
            put(la::kUsageLampId, lamp);
            put(la::kUsageRedLevelCount, spec.red);
            put(la::kUsageGreenLevelCount, spec.green);
            put(la::kUsageBlueLevelCount, spec.blue);
            put(la::kUsageIntensityLevelCount, spec.intensity);
            put(la::kUsageIsProgrammable, spec.programmable ? 1 : 0);
            return true;
        }
        error = "mock: unknown report";
        return false;
    }
};

struct MockTransport : IHidTransport {
    std::vector<HidDeviceInfo> devices;
    std::shared_ptr<MockSession> session;
    std::vector<HidDeviceInfo> enumerate() override { return devices; }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                      std::string&) override {
        // Session ki malkiyat test ke paas rehti hai taake bheje
        // gaye reports baad mein jaanche ja saken; driver ko ek
        // wrapper milta hai jo usi mock ko forward karta hai.
        struct Forward : IHidSession {
            std::shared_ptr<MockSession> inner;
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
            bool getFeature(uint8_t id, size_t size,
                            std::vector<uint8_t>& r,
                            std::string& e) override {
                return inner->getFeature(id, size, r, e);
            }
            std::vector<HidField> featureFields() override {
                return inner->featureFields();
            }
            bool setFieldValue(std::vector<uint8_t>& r,
                               const HidField& f, uint32_t v,
                               std::string& e) override {
                return inner->setFieldValue(r, f, v, e);
            }
            bool getFieldValue(const std::vector<uint8_t>& r,
                               const HidField& f, uint32_t& v,
                               std::string& e) override {
                return inner->getFieldValue(r, f, v, e);
            }
        };
        auto forward = std::make_unique<Forward>();
        forward->inner = session;
        return forward;
    }
};

DeviceRecord razerKeyboard() {
    DeviceRecord rec;
    rec.manufacturer = "Razer";
    rec.model = "BlackWidow V3";
    rec.category = "keyboard";
    rec.vid = 0x1532;
    rec.pid = 0x024E;
    rec.present = true;
    return rec;
}

std::shared_ptr<MockTransport> transportWith(
    std::shared_ptr<MockSession> session, bool collection = true) {
    auto transport = std::make_shared<MockTransport>();
    transport->session = session;
    HidDeviceInfo info;
    info.path = "mock-lamparray";
    info.vid = 0x1532;
    info.pid = 0x024E;
    info.usagePage = collection ? la::kUsagePage : 0x01;
    info.usage = collection ? la::kUsageLampArray : 0x06;
    info.featureReportLength = 64;
    transport->devices.push_back(info);
    return transport;
}

EffectSettings staticRed() {
    EffectSettings settings;
    settings.effect = "static";
    settings.color = {255, 128, 0};
    settings.brightness = 50;
    return settings;
}

const std::vector<uint8_t>* lastRange(const MockSession& session) {
    for (auto it = session.sentFeatures.rbegin();
         it != session.sentFeatures.rend(); ++it)
        if (!it->empty() && (*it)[0] == 15) return &*it;
    return nullptr;
}

}  // namespace

int main() {
    // Scaling helpers: had kabhi level count se aage nahi.
    CHECK(lampArrayScaleChannel(255, 255) == 255, "scale full");
    CHECK(lampArrayScaleChannel(255, 100) == 100, "scale capped");
    CHECK(lampArrayScaleChannel(128, 100) == 50, "scale mid");
    CHECK(lampArrayScaleChannel(255, 0) == 0, "scale unsupported");
    CHECK(lampArrayScaleChannel(0, 255) == 0, "scale zero");
    CHECK(lampArrayScaleBrightness(100, 255) == 255, "bright full");
    CHECK(lampArrayScaleBrightness(50, 200) == 100, "bright half");
    CHECK(lampArrayScaleBrightness(0, 255) == 0, "bright zero");
    CHECK(lampArrayScaleBrightness(150, 255) == 255, "bright clamp");

    // Probe: collection ho to haan, na ho to saaf inkaar.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {{}, {}};
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(driver.probe(razerKeyboard(), error), "probe collection");
        LampArrayDriver none(transportWith(session, false));
        CHECK(!none.probe(razerKeyboard(), error) && !error.empty(),
              "probe refuses without collection");
        auto absent = razerKeyboard();
        absent.present = false;
        CHECK(!driver.probe(absent, error), "probe refuses absent");
    }

    // Static apply: sab lamps ke kam tareen level counts par
    // scale, autonomous pehle band, range 0..count-1.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {{255, 255, 255, 255, true},
                          {100, 200, 50, 200, true},
                          {255, 255, 255, 255, true}};
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(driver.apply(razerKeyboard(), staticRed(), error),
              "static apply succeeds");
        const auto* range = lastRange(*session);
        CHECK(range != nullptr, "range report sent");
        if (range) {
            CHECK(session->decode(*range, 15, la::kUsageUpdateFlags) ==
                      1,
                  "update complete flag");
            CHECK(session->decode(*range, 15, la::kUsageLampIdStart) ==
                      0,
                  "range start");
            CHECK(session->decode(*range, 15, la::kUsageLampIdEnd) ==
                      2,
                  "range end");
            CHECK(session->decode(*range, 15, la::kUsageRedChannel) ==
                      100,
                  "red scaled to min level count");
            CHECK(session->decode(*range, 15, la::kUsageGreenChannel) ==
                      100,
                  "green scaled to min level count");
            CHECK(session->decode(*range, 15, la::kUsageBlueChannel) ==
                      0,
                  "blue zero");
            CHECK(session->decode(*range, 15,
                                  la::kUsageIntensityChannel) == 100,
                  "intensity scaled to min level count");
        }
        CHECK(session->autonomousWrites.size() == 1 &&
                  session->autonomousWrites[0] == 0,
              "autonomous disabled before update");
    }

    // Off: sab channels zero.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {{}, {}};
        LampArrayDriver driver(transportWith(session));
        EffectSettings off;
        off.effect = "off";
        std::string error;
        CHECK(driver.apply(razerKeyboard(), off, error), "off apply");
        const auto* range = lastRange(*session);
        CHECK(range &&
                  session->decode(*range, 15, la::kUsageRedChannel) ==
                      0 &&
                  session->decode(*range, 15,
                                  la::kUsageIntensityChannel) == 0,
              "off sends zeros");
    }

    // Unsupported effect / brightness: kuch send nahi hota.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {{}};
        LampArrayDriver driver(transportWith(session));
        EffectSettings bad;
        bad.effect = "rainbow";
        std::string error;
        CHECK(!driver.apply(razerKeyboard(), bad, error),
              "rainbow refused");
        CHECK(session->sentFeatures.empty(),
              "refusal sends nothing");
        EffectSettings bright = staticRed();
        bright.brightness = 101;
        CHECK(!driver.apply(razerKeyboard(), bright, error),
              "brightness refused");
        CHECK(session->sentFeatures.empty(),
              "brightness refusal sends nothing");
    }

    // Range report ghayab: refuse, autonomous ko haath nahi.
    {
        auto session = std::make_shared<MockSession>(true, false);
        session->lamps = {{}};
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(!driver.apply(razerKeyboard(), staticRed(), error),
              "missing range report refused");
        CHECK(session->autonomousWrites.empty(),
              "autonomous untouched on refusal");
        CHECK(lastRange(*session) == nullptr, "no range sent");
    }

    // Ghalat lamp ka jawab: refuse, update nahi jata.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {{}, {}};
        session->wrongLamp = true;
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(!driver.apply(razerKeyboard(), staticRed(), error),
              "wrong lamp refused");
        CHECK(session->autonomousWrites.empty(),
              "wrong lamp: autonomous untouched");
        CHECK(lastRange(*session) == nullptr,
              "wrong lamp: no range sent");
    }

    // Range set fail: autonomous wapas on, error saaf.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {{}};
        session->failRangeSet = true;
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(!driver.apply(razerKeyboard(), staticRed(), error) &&
                  !error.empty(),
              "range failure reported");
        CHECK(session->autonomousWrites.size() == 2 &&
                  session->autonomousWrites[0] == 0 &&
                  session->autonomousWrites[1] == 1,
              "autonomous restored after failure");
    }

    // Autonomous field hi na ho: apply phir bhi chalta hai,
    // restore saaf refuse karta hai.
    {
        auto session = std::make_shared<MockSession>(false, true);
        session->lamps = {{}};
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(driver.apply(razerKeyboard(), staticRed(), error),
              "apply without autonomous field");
        CHECK(!driver.restore(razerKeyboard(), error) &&
                  !error.empty(),
              "restore refuses without autonomous field");
    }

    // Restore: autonomous on.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {{}};
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(driver.restore(razerKeyboard(), error), "restore works");
        CHECK(session->autonomousWrites.size() == 1 &&
                  session->autonomousWrites[0] == 1,
              "restore enables autonomous");
    }

    // Fixed-color lamp: RGB zero, sirf intensity jata hai.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {{0, 0, 0, 255, false}};
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(driver.apply(razerKeyboard(), staticRed(), error),
              "fixed color apply");
        const auto* range = lastRange(*session);
        CHECK(range &&
                  session->decode(*range, 15, la::kUsageRedChannel) ==
                      0 &&
                  session->decode(*range, 15,
                                  la::kUsageIntensityChannel) == 128,
              "fixed color sends intensity only");
    }

    // Lamp count zero: refuse.
    {
        auto session = std::make_shared<MockSession>();
        session->lamps = {};
        LampArrayDriver driver(transportWith(session));
        std::string error;
        CHECK(!driver.apply(razerKeyboard(), staticRed(), error),
              "zero lamps refused");
        CHECK(lastRange(*session) == nullptr, "zero lamps: no range");
    }

    // Universal pehchan: kind mapping + attributes sirf parhna,
    // brand jo bhi ho. Unknown kind par category khaali.
    {
        CHECK(std::string(lampArrayKindCategory(la::kKindKeyboard)) ==
                  "keyboard",
              "kind keyboard");
        CHECK(std::string(lampArrayKindCategory(la::kKindMouse)) ==
                  "mouse",
              "kind mouse");
        CHECK(std::string(lampArrayKindCategory(la::kKindHeadset)) ==
                  "headset",
              "kind headset");
        CHECK(std::string(lampArrayKindCategory(
                  la::kKindPeripheral)) == "mousepad",
              "kind peripheral");
        CHECK(std::string(lampArrayKindCategory(la::kKindChassis))
                  .empty(),
              "kind chassis has no hub category");
        CHECK(std::string(lampArrayKindCategory(999)).empty(),
              "unknown kind has no category");
        auto session = std::make_shared<MockSession>();
        session->lamps = {{}, {}, {}};
        LampArrayDriver driver(transportWith(session));
        LampArrayInfo info;
        std::string error;
        CHECK(driver.readAttributes(0x1532, 0x024E, info, error),
              "readAttributes works");
        CHECK(info.kind == la::kKindKeyboard && info.lampCount == 3,
              "readAttributes kind and count");
        CHECK(session->sentFeatures.empty(),
              "readAttributes sends no lighting command");
        CHECK(!driver.readAttributes(0x046D, 0x1234, info, error),
              "readAttributes refuses unknown device");
    }

    std::printf("lamparray: %d checks, %d failures\n", checks,
                failures);
    return failures == 0 ? 0 : 1;
}
