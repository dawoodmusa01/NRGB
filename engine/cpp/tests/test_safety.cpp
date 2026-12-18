// Dawood ka sakht safety order (2026-12-12) tests:
// - Motherboard ko kuch nahi hona chahiye; thodi si bhi galti detect ho
//   to app khud control band kar de aur saaf bata de issue kya hai.
// - Motherboard par ek galti = poora control band, retry bilkul nahi,
//   khud dobara koshish kabhi nahi, sirf user reset par wapas.
// - RAM scope se bahar; fans motherboard headers se, mouse agar ho sake.
// Mock driver sirf logic ka saboot hai, hardware compatibility ka nahi.
#include "urgb/board_lighting_driver.hpp"
#include "urgb/logger.hpp"
#include "urgb/safety.hpp"
#include "urgb/selection.hpp"
#include "urgb/ui_model.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>

static int failures = 0;
static int passes = 0;
#define CHECK(cond, name) do { \
    if (cond) { std::printf("PASS %s\n", name); ++passes; } \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;
namespace fs = std::filesystem;

struct MockDriver : IDriver {
    int applyCount = 0;
    int restoreCount = 0;
    bool restoreOk = true;
    std::set<std::string> failIds;        // hamesha fail
    std::set<std::string> timeoutOnceIds; // pehli dafa timeout, phir theek
    std::set<std::string> claimIds;       // khaali = status se claim
    std::string failText = "transport write fail";
    std::string name() const override { return "mock"; }
    bool probe(const DeviceRecord& d, std::string&) override {
        if (!claimIds.empty()) return claimIds.count(d.id) != 0;
        return mayReceiveCommands(d.status);
    }
    bool apply(const DeviceRecord& d, const EffectSettings&,
               std::string& error) override {
        ++applyCount;
        if (timeoutOnceIds.count(d.id)) {
            timeoutOnceIds.erase(d.id);
            error = "timeout: jawab waqt par nahi aaya";
            return false;
        }
        if (failIds.count(d.id)) { error = failText; return false; }
        return true;
    }
    bool restore(const DeviceRecord&, std::string& error) override {
        ++restoreCount;
        if (!restoreOk) error = "mock restore fail";
        return restoreOk;
    }
};

static DeviceRecord make(const std::string& id, const std::string& category,
                         CompatibilityStatus status, bool present = true,
                         bool restore = true) {
    DeviceRecord d;
    d.id = id; d.category = category; d.status = status; d.present = present;
    d.connection = category == "ram" ? "smbus" : "usb-hid";
    d.saveRestoreSupport = restore;
    d.effects = {"static", "rainbow"};
    return d;
}

struct Rig {
    Logger logger;
    OwnershipManager ownership;
    DriverManager drivers{ownership, logger};
    SelectionManager selection{ownership, drivers, logger};
    std::shared_ptr<MockDriver> mock = std::make_shared<MockDriver>();
    Rig() {
        drivers.addDriver(mock);
        selection.registerDevices({
            make("mobo-1", "motherboard", CompatibilityStatus::PartiallySupported),
            make("gpu-1", "gpu", CompatibilityStatus::PartiallySupported),
            make("mouse-1", "mouse", CompatibilityStatus::FullySupported, true, false),
            make("ram-1", "ram", CompatibilityStatus::DetectedOnly, false, false),
        });
    }
};

int main() {
    std::string reason, warning, error;
    EffectSettings settings;  // static, 100, 50, forward

    // --- Supervisor bunyaad ---
    CHECK(isMotherboardCritical("motherboard", "usb-hid"),
          "motherboard critical hai");
    CHECK(isMotherboardCritical("fan", "header"),
          "header par laga fan motherboard-critical hai");
    CHECK(isMotherboardCritical("argb-header", "usb-hid"),
          "argb header motherboard-critical hai");
    CHECK(!isMotherboardCritical("fan", "usb-hid"),
          "alag usb fan controller motherboard-critical nahi");
    CHECK(!isMotherboardCritical("mouse", "usb-hid") &&
          !isMotherboardCritical("ram", "smbus"),
          "mouse/ram motherboard-critical nahi");
    CHECK(classifyFailure("timeout ho gaya") == IssueKind::Timeout,
          "timeout pehchana gaya");
    CHECK(classifyFailure("unexpected marker reply") == IssueKind::UnexpectedReply,
          "ajeeb jawab pehchana gaya");
    CHECK(classifyFailure("exclusive access conflict") == IssueKind::Conflict,
          "conflict pehchana gaya");
    CHECK(classifyFailure("kuch aur") == IssueKind::TransportError,
          "na-maloom galti sab se sakht qisam");
    {
        SafetySupervisor sup;
        RetryPolicy rp;
        CHECK(!sup.retryAllowed("motherboard", "usb-hid",
                                FailureKind::TransientTimeout, 0, rp),
              "motherboard par retry kabhi nahi");
        CHECK(sup.retryAllowed("mouse", "usb-hid",
                               FailureKind::TransientTimeout, 0, rp),
              "mouse par aarzi timeout par bounded retry");
        auto issue = sup.reportIssue("mobo-1", "motherboard", "usb-hid",
                                     IssueKind::Timeout, "jawab nahi aaya",
                                     true, 1797050000000LL);
        CHECK(sup.halted() && sup.deviceTripped("mobo-1") && issue.controlHalted,
              "motherboard galti par poora control halt");
        std::string line = formatIssue(issue);
        CHECK(line.find("2026-") != std::string::npos &&
              line.find("[safety]") != std::string::npos &&
              line.find("jawab nahi aaya") != std::string::npos &&
              line.find("ALL CONTROL STOPPED") != std::string::npos,
              "issue log line waqt aur wajah ke saath");
        CHECK(!sup.resetByUser(false) && sup.halted(),
              "user reset ke baghair band nahi khulta");
        CHECK(sup.resetByUser(true) && !sup.halted() &&
              !sup.deviceTripped("mobo-1"),
              "user ke pakke reset par hi control wapas");
    }
    // Pehchan pakki na ho to validation refuse.
    {
        CommandRequest r;
        r.deviceId = "mobo-1"; r.category = "motherboard";
        r.status = CompatibilityStatus::PartiallySupported;
        r.ownershipGranted = true; r.devicePresent = true;
        r.settings = settings; r.verifiedEffects = {"static"};
        auto v = validateCommand(r);
        CHECK(!v.allowed && v.error == SafetyError::IdentityUncertain,
              "pehchan pakki na ho to command refuse");
        r.identityVerified = true; r.devicePresent = false;
        v = validateCommand(r);
        CHECK(!v.allowed && v.error == SafetyError::DeviceNotPresent,
              "device laga na ho to command refuse");
    }

    // --- Motherboard command fail: ek koshish, poora control band ---
    {
        Rig rig;
        rig.mock->failIds = {"mobo-1"};
        rig.mock->failText = "timeout: jawab waqt par nahi aaya";
        rig.selection.select("mobo-1", reason);
        rig.selection.select("gpu-1", reason);
        CHECK(!rig.selection.applyEffect("mobo-1", settings, error),
              "motherboard command fail");
        CHECK(rig.mock->applyCount == 1,
              "motherboard par sirf ek koshish, retry bilkul nahi");
        CHECK(rig.selection.controlHalted(),
              "motherboard galti par poora control band");
        CHECK(!rig.selection.isActive("mobo-1") &&
              !rig.selection.isDesired("mobo-1"),
              "ownership release, deselected");
        const SafeModeInfo* sm = rig.selection.safeMode("mobo-1");
        CHECK(sm && sm->title == "CONTROL STOPPED — MOTHERBOARD SAFETY",
              "safe mode title motherboard safety");
        CHECK(sm && sm->restoration == RestorationState::Confirmed,
              "purani roshni wapas confirm");
        CHECK(error.find("timeout") != std::string::npos &&
              error.find("RGB restoration: Confirmed") != std::string::npos &&
              error.find("ALL CONTROL STOPPED") != std::string::npos,
              "saaf message: issue, restoration, control band");
        CHECK(rig.selection.globalSyncDevices().empty(),
              "halt par global sync khaali");
        int before = rig.mock->applyCount;
        CHECK(!rig.selection.applyEffect("gpu-1", settings, error) &&
              rig.mock->applyCount == before,
              "halt ke baad doosre device ko bhi command nahi");
        CHECK(!rig.selection.select("gpu-1", reason),
              "halt ke baad select bhi band");
        CHECK(!rig.selection.checkAgain("mobo-1", OwnershipEvidence::VerifiedFree),
              "Check Again se galti wala band nahi khulta");
        CHECK(!rig.selection.resetSafety("mobo-1", false,
                                         OwnershipEvidence::VerifiedFree) &&
              rig.selection.controlHalted(),
              "user confirm ke baghair reset nahi");
        CHECK(rig.selection.resetSafety("mobo-1", true,
                                        OwnershipEvidence::VerifiedFree) &&
              !rig.selection.controlHalted() &&
              !rig.selection.isActive("mobo-1"),
              "user reset par band khatam, device deselected hi rehta hai");
        rig.mock->failIds.clear();
        CHECK(rig.selection.select("mobo-1", reason) &&
              rig.selection.applyEffect("mobo-1", settings, error),
              "reset ke baad khud select karke command chalta hai");
    }
    // Restoration confirm na ho to saaf likha aaye.
    {
        Rig rig;
        rig.mock->failIds = {"mobo-1"};
        rig.mock->restoreOk = false;
        rig.selection.select("mobo-1", reason);
        CHECK(!rig.selection.applyEffect("mobo-1", settings, error),
              "motherboard fail, restore bhi fail");
        const SafeModeInfo* sm = rig.selection.safeMode("mobo-1");
        CHECK(sm && sm->restoration == RestorationState::Unconfirmed &&
              error.find("RGB restoration: Unconfirmed") != std::string::npos,
              "restoration confirm nahi to saaf Unconfirmed");
        int restores = rig.mock->restoreCount;
        auto rec = make("mobo-1", "motherboard",
                        CompatibilityStatus::PartiallySupported);
        CHECK(!rig.drivers.restore(rec, error) &&
              rig.mock->restoreCount == restores,
              "halt ke baad restore ki dobara koshish nahi");
    }
    // Validation galti: command gaya hi nahi, phir bhi motherboard band.
    {
        Rig rig;
        rig.selection.select("mobo-1", reason);
        EffectSettings bad = settings; bad.brightness = 150;
        CHECK(!rig.selection.applyEffect("mobo-1", bad, error) &&
              rig.mock->applyCount == 0,
              "validation fail par command bheja hi nahi gaya");
        CHECK(rig.selection.controlHalted(),
              "motherboard validation galti par bhi poora control band");
    }
    // Pehchan pakki nahi: koi driver claim na kare / do driver dawa karein.
    {
        Rig rig;
        rig.mock->claimIds = {"gpu-1"};
        rig.selection.select("mobo-1", reason);
        CHECK(!rig.selection.applyEffect("mobo-1", settings, error) &&
              rig.mock->applyCount == 0 && rig.selection.controlHalted() &&
              error.find("[identity-unverified]") != std::string::npos,
              "pehchan pakki na ho to motherboard command refuse + band");
        const SafeModeInfo* sm = rig.selection.safeMode("mobo-1");
        CHECK(sm && sm->restoration == RestorationState::Unconfirmed,
              "pehchan shak par restore command bhi nahi, Unconfirmed saaf");
    }
    {
        Rig rig;
        auto second = std::make_shared<MockDriver>();
        rig.drivers.addDriver(second);  // dono motherboard claim karte hain
        rig.selection.select("mobo-1", reason);
        CHECK(!rig.selection.applyEffect("mobo-1", settings, error) &&
              rig.mock->applyCount == 0 && second->applyCount == 0 &&
              rig.selection.controlHalted(),
              "do driver dawa karein to pehchan shak, command refuse");
    }
    // Device laga nahi: command nahi, motherboard band.
    {
        Rig rig;
        auto rec = make("mobo-1", "motherboard",
                        CompatibilityStatus::PartiallySupported, false);
        rig.selection.select("mobo-1", reason);
        CHECK(!rig.drivers.apply(rec, settings, error) &&
              rig.mock->applyCount == 0 && rig.selection.controlHalted(),
              "motherboard laga na ho to command refuse + band");
    }

    // --- Mouse: aarzi timeout par retry, lagataar galti par sirf mouse band ---
    {
        Rig rig;
        rig.mock->timeoutOnceIds = {"mouse-1"};
        rig.selection.select("mouse-1", reason);
        CHECK(rig.selection.applyEffect("mouse-1", settings, error) &&
              rig.mock->applyCount == 2 && !rig.selection.controlHalted(),
              "mouse aarzi timeout par bounded retry se theek");
    }
    {
        Rig rig;
        rig.mock->failIds = {"mouse-1"};
        rig.mock->failText = "timeout: jawab waqt par nahi aaya";
        rig.selection.select("mouse-1", reason);
        rig.selection.select("mobo-1", reason);
        CHECK(!rig.selection.applyEffect("mouse-1", settings, error),
              "mouse lagataar timeout par fail");
        CHECK(rig.mock->applyCount == 3,
              "mouse par bounded retry (1 + 2), is se zyada nahi");
        CHECK(!rig.selection.controlHalted() &&
              rig.selection.safeMode("mouse-1") != nullptr &&
              !rig.selection.isActive("mouse-1"),
              "sirf mouse SAFE MODE, poora control band nahi");
        CHECK(rig.selection.applyEffect("mobo-1", settings, error),
              "mouse galti ke baad motherboard chalta hai");
        CHECK(rig.selection.resetSafety("mouse-1", true,
                                        OwnershipEvidence::VerifiedFree),
              "mouse user reset se wapas");
    }
    // RAM: command kabhi nahi, hifazati refuse par band bhi nahi.
    {
        Rig rig;
        auto ram = make("ram-1", "ram", CompatibilityStatus::FullySupported, true);
        CHECK(!rig.drivers.apply(ram, settings, error) &&
              rig.mock->applyCount == 0 && !rig.selection.controlHalted() &&
              !rig.drivers.safety().deviceTripped("ram-1"),
              "RAM ko command kabhi nahi, scope se bahar");
        CHECK(!rig.drivers.restore(ram, error) && rig.mock->restoreCount == 0,
              "RAM ko restore command bhi kabhi nahi");
    }
    // Bahari conflict: sirf woh device SAFE MODE, baaki chalte hain.
    {
        Rig rig;
        rig.selection.select("mobo-1", reason);
        rig.selection.select("gpu-1", reason);
        rig.selection.assessOwnership("mobo-1",
                                      OwnershipEvidence::VerifiedVendorOwned);
        CHECK(rig.selection.safeMode("mobo-1") != nullptr &&
              !rig.selection.controlHalted() &&
              rig.selection.applyEffect("gpu-1", settings, error),
              "vendor conflict par sirf woh device band, baaki chalte hain");
    }
    // Queue: motherboard galti par baaki queued writes cancel.
    {
        Rig rig;
        rig.mock->failIds = {"mobo-1"};
        rig.selection.select("mobo-1", reason);
        rig.selection.select("gpu-1", reason);
        auto moboRec = make("mobo-1", "motherboard",
                            CompatibilityStatus::PartiallySupported);
        auto gpuRec = make("gpu-1", "gpu", CompatibilityStatus::PartiallySupported);
        CHECK(rig.drivers.queueApply(moboRec, settings, error) &&
              rig.drivers.queueApply(gpuRec, settings, error),
              "queue mein do writes");
        CHECK(rig.drivers.processQueue(error) == 0 &&
              rig.drivers.queuedCount("gpu-1") == 0 &&
              rig.selection.controlHalted(),
              "motherboard galti par queue band, baaki writes cancel");
    }
    // Issue log file mein waqt ke saath.
    {
        fs::path logPath = fs::temp_directory_path() / "nrgb-safety-test.log";
        std::error_code ec; fs::remove(logPath, ec);
        Logger fileLogger(logPath.string());
        OwnershipManager ownership;
        DriverManager drivers(ownership, fileLogger);
        auto mock = std::make_shared<MockDriver>();
        mock->failIds = {"mobo-1"};
        drivers.addDriver(mock);
        SelectionManager selection(ownership, drivers, fileLogger);
        selection.registerDevices({make("mobo-1", "motherboard",
                                        CompatibilityStatus::PartiallySupported)});
        selection.select("mobo-1", reason);
        selection.applyEffect("mobo-1", settings, error);
        std::ifstream in(logPath);
        std::string all((std::istreambuf_iterator<char>(in)),
                        std::istreambuf_iterator<char>());
        CHECK(all.find("[safety]") != std::string::npos &&
              all.find("issue=") != std::string::npos &&
              all.find("ALL CONTROL STOPPED") != std::string::npos,
              "har issue log file mein waqt ke saath likha gaya");
        CHECK(selection.lastSafetyIssue().find("mobo-1") != std::string::npos,
              "aakhri issue saaf wajah ke saath milta hai");
        fs::remove(logPath, ec);
    }
    // User reset: conflict record na ho to command-galti band khulta hai;
    // vendor conflict ho to reset refuse, band barqarar.
    {
        Rig rig;
        rig.mock->failIds = {"mobo-1"};
        rig.selection.select("mobo-1", reason);
        rig.selection.applyEffect("mobo-1", settings, error);
        CHECK(rig.selection.resetSafety("mobo-1", true,
                                        OwnershipEvidence::UnknownOwnership) &&
              !rig.selection.controlHalted(),
              "conflict na ho to user reset par band khulta hai");
    }
    {
        Rig rig;
        rig.mock->failIds = {"mobo-1"};
        rig.selection.select("mobo-1", reason);
        rig.selection.applyEffect("mobo-1", settings, error);
        CHECK(!rig.selection.resetSafety(
                  "mobo-1", true, OwnershipEvidence::VerifiedVendorOwned) &&
              rig.selection.controlHalted(),
              "vendor ownership saboot ho to reset refuse, band barqarar");
    }
    // Dashboard par halt saaf dikhe.
    {
        Rig rig;
        rig.mock->failIds = {"mobo-1"};
        rig.selection.select("mobo-1", reason);
        rig.selection.applyEffect("mobo-1", settings, error);
        auto dash = buildNrgbDashboard(rig.selection, {}, false, {},
                                       "Default", settings);
        CHECK(dash.systemStatus == "CONTROL STOPPED",
              "dashboard par CONTROL STOPPED saaf dikhta hai");
    }
    // motherboard lighting driver andar ki hifazat: khaali channel / LED ginati na-maloom /
    // ajeeb channel naam par motherboard ko packet nahi jata.
    {
        BoardLightingDriver boardLighting(nullptr);
        auto rec = make("asus-board-lighting-0b05-19af", "motherboard",
                        CompatibilityStatus::PartiallySupported);
        rec.vid = BoardLightingDriver::kVid; rec.pid = BoardLightingDriver::kPid;
        rec.effects = {"static", "rainbow"};
        boardLighting.setSelectedChannels({});
        CHECK(!boardLighting.apply(rec, settings, error) &&
              error.find("[no-channel-selected]") != std::string::npos,
              "khaali channel par motherboard command nahi");
        boardLighting.setSelectedChannels({"onboard"});
        CHECK(!boardLighting.apply(rec, settings, error) &&
              error.find("[device-not-detected]") != std::string::npos,
              "LED ginati na-maloom ho to andaza packet nahi");
        boardLighting.setSelectedChannels({"argbX"});
        CHECK(!boardLighting.apply(rec, settings, error) &&
              error.find("[identity-unverified]") != std::string::npos,
              "ajeeb channel naam par motherboard command nahi");
    }

    std::printf("\n%d passed, %d failed\n", passes, failures);
    std::printf(failures ? "SAFETY TESTS FAILED\n" : "ALL SAFETY TESTS PASSED\n");
    return failures ? 1 : 0;
}
