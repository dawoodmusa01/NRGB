// N/RGB blueprint tests: minimal dashboard model + Motherboard Lighting Service safe
// mode. Mock driver sirf unit test ke liye hai; ye hardware compatibility
// ka saboot nahi. Asal hardware test light aane ke baad PC par hoga.
#include "urgb/board_lighting_driver.hpp"
#include "urgb/logger.hpp"
#include "urgb/selection.hpp"
#include "urgb/ui_model.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;

struct MockDriver : IDriver {
    int applyCount = 0;
    int restoreCount = 0;
    bool restoreOk = true;
    std::string failDevice;
    std::string failMessage = "exclusive access conflict";
    std::string name() const override { return "mock"; }
    bool probe(const DeviceRecord& d, std::string&) override {
        return d.status == CompatibilityStatus::PartiallySupported ||
               d.status == CompatibilityStatus::FullySupported;
    }
    bool apply(const DeviceRecord& device, const EffectSettings&, std::string& error) override {
        ++applyCount;
        if (!failDevice.empty() && device.id == failDevice) {
            error = failMessage;
            return false;
        }
        return true;
    }
    bool restore(const DeviceRecord&, std::string& error) override {
        ++restoreCount;
        if (!restoreOk) error = "mock restore fail";
        return restoreOk;
    }
};

static DeviceRecord make(const std::string& id, const std::string& category,
                         CompatibilityStatus status, bool present, bool restore = true) {
    DeviceRecord d;
    d.id = id; d.category = category; d.status = status; d.present = present;
    d.connection = category == "ram" ? "smbus" : "usb-hid";
    d.saveRestoreSupport = restore;
    d.effects = {"static", "rainbow"};
    d.brightnessSupport = true;
    d.speedSupport = true;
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
            make("asus-board-lighting-0b05-19af", "motherboard",
                 CompatibilityStatus::PartiallySupported, true),
            make("gpu-1", "gpu", CompatibilityStatus::PartiallySupported, true),
            make("glorious-model-o-258a-0036", "mouse",
                 CompatibilityStatus::DetectedOnly, true, false),
            make("bloody-ms68-1956-ba11", "keyboard",
                 CompatibilityStatus::Unsupported, true, false),
            make("gskill-trident-z5-neo", "ram",
                 CompatibilityStatus::DetectedOnly, false, false),
        });
    }
};

static const NrgbDeviceRow* rowFor(const NrgbDashboard& d, const std::string& name) {
    for (const auto& r : d.devices)
        if (r.displayName == name) return &r;
    return nullptr;
}

int main() {
    const std::string mobo = "asus-board-lighting-0b05-19af";
    const std::string gpu = "gpu-1";
    std::string reason, warning, error;
    EffectSettings settings;

    // 1. Motherboard Lighting Service installed lekin chal nahi raha / chal raha hai lekin
    //    Motherboard Lighting Service control nahi: conflict NAHI, device select hota hai.
    {
        Rig rig;
        auto st = rig.selection.assessOwnership(
            mobo, OwnershipEvidence::VendorAppRunningOnly);
        CHECK(st == DeviceUiState::Detected && !rig.selection.safeMode(mobo),
              "msi running only is not a conflict");
        CHECK(rig.selection.select(mobo, reason), "select works while msi merely running");
        CHECK(rig.selection.deviceState(mobo) == DeviceUiState::Selected,
              "selected is not control active yet");
        CHECK(rig.selection.applyEffect(mobo, settings, error),
              "apply succeeds through verified backend");
        CHECK(rig.selection.deviceState(mobo) == DeviceUiState::ControlActive,
              "control active only after real write");
    }

    // 2. Motherboard Lighting Service asal mein control kar raha hai (verified vendor-owned):
    //    SAFE MODE, writes band, queued cancel, baaki device chalta hai.
    {
        Rig rig;
        rig.selection.select(mobo, reason);
        rig.selection.select(gpu, reason);
        rig.selection.applyEffect(mobo, settings, error);
        auto moboRec = make(mobo, "motherboard",
                            CompatibilityStatus::PartiallySupported, true);
        CHECK(rig.drivers.queueApply(moboRec, settings, error), "queue write before conflict");
        auto st = rig.selection.assessOwnership(
            mobo, OwnershipEvidence::VerifiedVendorOwned);
        CHECK(st == DeviceUiState::SafeMode, "verified vendor-owned enters safe mode");
        const SafeModeInfo* sm = rig.selection.safeMode(mobo);
        CHECK(sm && sm->cancelledWrites == 1, "queued writes cancelled on conflict");
        CHECK(!rig.selection.isActive(mobo) && !rig.selection.isDesired(mobo),
              "ownership released and deselected in safe mode");
        // Vendor-owned device par restore write bhi nahi jata:
        // restoration sachhai se Unconfirmed, restoreCount 0.
        CHECK(sm && sm->restoration == RestorationState::Unconfirmed &&
                  rig.mock->restoreCount == 0,
              "no restore write to vendor-owned device");
        CHECK(!rig.selection.applyEffect(mobo, settings, error),
              "writes blocked in safe mode");
        CHECK(rig.selection.isActive(gpu), "other device remains operational");
        CHECK(rig.selection.applyEffect(gpu, settings, error),
              "other device still writes during conflict");
        CHECK(!rig.selection.select(mobo, reason), "select refused in safe mode");

        // Recovery: Check Again verified free -> safe mode khatam, lekin
        // device deselected hi rehta hai, khud ownership wapas nahi.
        CHECK(rig.selection.checkAgain(mobo, OwnershipEvidence::VerifiedFree),
              "check again clears safe mode when free");
        CHECK(!rig.selection.isActive(mobo) && !rig.selection.isDesired(mobo),
              "device stays deselected after recovery");
        CHECK(rig.selection.select(mobo, reason),
              "user manually reselects after recovery");
    }

    // 3. Exclusive-access conflict + restoration unsupported sachhai.
    {
        Rig rig;
        rig.mock->restoreOk = false;
        rig.selection.select(mobo, reason);
        rig.selection.applyEffect(mobo, settings, error);
        rig.selection.assessOwnership(mobo, OwnershipEvidence::ExclusiveAccessConflict);
        const SafeModeInfo* sm = rig.selection.safeMode(mobo);
        CHECK(sm && sm->restoration == RestorationState::Unconfirmed,
              "failed restore is unconfirmed, never confirmed");
        CHECK(!rig.selection.checkAgain(mobo, OwnershipEvidence::ExclusiveAccessConflict),
              "check again keeps safe mode while conflict remains");
        CHECK(rig.selection.safeMode(mobo) != nullptr, "safe mode persists");
    }

    // 4. Unknown ownership -> SAFE MODE (UNKNOWN OWNERSHIP), poori app nahi.
    {
        Rig rig;
        rig.selection.select(mobo, reason);
        rig.selection.select(gpu, reason);
        auto st = rig.selection.assessOwnership(mobo, OwnershipEvidence::UnknownOwnership);
        CHECK(st == DeviceUiState::UnknownOwnership, "unknown ownership state shown");
        CHECK(rig.selection.safeMode(mobo) != nullptr, "unknown ownership enters safe mode");
        CHECK(rig.selection.isActive(gpu), "app not disabled by one unknown device");
    }

    // 5. Deselect restoration states + deselect RGB OFF nahi hai.
    {
        Rig rig;
        rig.selection.select(mobo, reason);
        rig.selection.applyEffect(mobo, settings, error);
        rig.selection.deselect(mobo, warning);
        CHECK(rig.selection.deviceState(mobo) == DeviceUiState::DefaultFirmwareControl,
              "deselect with confirmed restore is firmware control");
        CHECK(rig.selection.restorationState(mobo) == RestorationState::Confirmed,
              "deselect restoration confirmed");
        Rig rig2;
        rig2.mock->restoreOk = false;
        rig2.selection.select(mobo, reason);
        rig2.selection.applyEffect(mobo, settings, error);
        rig2.selection.deselect(mobo, warning);
        CHECK(rig2.selection.deviceState(mobo) == DeviceUiState::Deselected,
              "deselect unconfirmed restore stays deselected");
        CHECK(!warning.empty(), "deselect warning shown when restore unconfirmed");
    }

    // 6. Disconnect/reconnect: safe mode mein khud recover nahi.
    {
        Rig rig;
        rig.selection.select(mobo, reason);
        DetectionResult gone;
        gone.devices = {make(mobo, "motherboard",
                             CompatibilityStatus::PartiallySupported, false)};
        rig.selection.refresh(gone);
        CHECK(rig.selection.deviceState(mobo) == DeviceUiState::Disconnected,
              "disconnected state shown");
        DetectionResult back;
        back.devices = {make(mobo, "motherboard",
                             CompatibilityStatus::PartiallySupported, true)};
        auto rep = rig.selection.refresh(back);
        CHECK(rep.recovered.size() == 1 && rig.selection.isActive(mobo),
              "reconnect recovers desired selection");
        // Ab conflict, phir disconnect/reconnect: khud ownership wapas nahi.
        rig.selection.assessOwnership(mobo, OwnershipEvidence::VerifiedVendorOwned);
        rig.selection.refresh(gone);
        auto rep2 = rig.selection.refresh(back);
        CHECK(rep2.recovered.empty() && !rig.selection.isActive(mobo),
              "safe mode device never auto-recovers on reconnect");
    }

    // 7. Shutdown during operation: queued cancel, nayi writes refuse.
    {
        Rig rig;
        rig.selection.select(mobo, reason);
        auto moboRec = make(mobo, "motherboard",
                            CompatibilityStatus::PartiallySupported, true);
        rig.drivers.queueApply(moboRec, settings, error);
        rig.drivers.shutdown();
        CHECK(rig.drivers.queuedCount(mobo) == 0, "shutdown cancels queued writes");
        CHECK(!rig.drivers.queueApply(moboRec, settings, error),
              "no new queued writes after shutdown");
        CHECK(!rig.drivers.apply(moboRec, settings, error),
              "no direct writes after shutdown");
        std::string e2;
        CHECK(rig.drivers.processQueue(e2) == 0, "nothing processed after shutdown");
    }

    // 8. Repeated conflict/recovery cycles.
    {
        Rig rig;
        for (int i = 0; i < 3; ++i) {
            CHECK(rig.selection.select(mobo, reason), "cycle select");
            rig.selection.assessOwnership(mobo, OwnershipEvidence::VerifiedVendorOwned);
            CHECK(rig.selection.safeMode(mobo) != nullptr, "cycle safe mode");
            CHECK(rig.selection.checkAgain(mobo, OwnershipEvidence::VerifiedFree),
                  "cycle recovery");
            CHECK(!rig.selection.isDesired(mobo), "cycle stays deselected");
        }
    }

    // 9. Dashboard model: layout, generic naam, headers ginati, sachhai.
    {
        Rig rig;
        rig.selection.select(mobo, reason);
        std::vector<BoardLightingChannel> channels = {
            {"onboard", "Motherboard", "Hardware test pending", "laga hua hai"},
            {"argb1", "ARGB Header 1", "Hardware test pending", "Connected fan or strip can't be detected"},
            {"argb2", "ARGB Header 2", "Hardware test pending", "Connected fan or strip can't be detected"},
            {"argb3", "ARGB Header 3", "Hardware test pending", "Connected fan or strip can't be detected"},
            {"argb4", "ARGB Header 4", "Hardware test pending", "Connected fan or strip can't be detected"},
        };
        auto dash = buildNrgbDashboard(rig.selection, channels, true,
                                       {"onboard", "argb1"}, "Default", settings);
        CHECK(dash.appName == "N/RGB", "app name is N/RGB");
        CHECK(dash.sidebar.size() == 3 && dash.sidebar[0] == "Home" &&
                  dash.sidebar[1] == "Settings" && dash.sidebar[2] == "About",
              "sidebar home settings about");
        CHECK(dash.systemStatus == "All Systems OK", "top bar all systems ok");
        int headerRows = 0;
        for (const auto& r : dash.devices)
            if (r.category == "argb-header") ++headerRows;
        CHECK(headerRows == 4, "four detected headers show four rows");
        const auto* moboRow = rowFor(dash, "Motherboard");
        CHECK(moboRow && moboRow->subtitle == "Onboard RGB", "motherboard subtitle");
        CHECK(moboRow && !moboRow->rgbOn,
              "rgb on false before control established");
        // RAM scope se bahar hai: screen par bilkul nahi aati.
        CHECK(rowFor(dash, "RAM") == nullptr, "ram never shown on screen");
        const auto* kbRow = rowFor(dash, "Keyboard");
        CHECK(kbRow && kbRow->subtitle == "USB" &&
                  kbRow->state == DeviceUiState::Unsupported &&
                  kbRow->statusText == "UNSUPPORTED" && !kbRow->toggleEnabled &&
                  !kbRow->rgbOn,
              "keyboard detected but unsupported, honest state, no rgb on");
        const auto* mouseRow = rowFor(dash, "Mouse");
        CHECK(mouseRow && mouseRow->statusText == "DETECTED ONLY" &&
                  mouseRow->note.find("Lighting test pending") != std::string::npos &&
                  !mouseRow->toggleEnabled && !mouseRow->rgbOn,
              "mouse detected, write test pending, honest state");
        bool modelNameLeak = false;
        for (const auto& r : dash.devices)
            if (r.displayName.find("Glorious") != std::string::npos ||
                r.displayName.find("Bloody") != std::string::npos ||
                r.displayName.find("G.Skill") != std::string::npos)
                modelNameLeak = true;
        CHECK(!modelNameLeak, "no specific model names in UI");
        // Ginti sirf detect hue devices par: Motherboard + GPU + Mouse +
        // Keyboard + 4 headers = 8; RAM ginti mein nahi. Selected:
        // Motherboard + ARGB Header 1 = 2.
        CHECK(dash.totalCount == 8 && dash.totalCount == (int)dash.devices.size() &&
                  dash.selectedCount == 2,
              "selected/total counts only detected devices, ram excluded");

        // Control establish honay ke baad hi RGB ON.
        rig.selection.applyEffect(mobo, settings, error);
        auto dash2 = buildNrgbDashboard(rig.selection, channels, true,
                                        {"onboard", "argb1"}, "Default", settings);
        const auto* moboRow2 = rowFor(dash2, "Motherboard");
        CHECK(moboRow2 && moboRow2->rgbOn &&
                  moboRow2->state == DeviceUiState::ControlActive,
              "rgb on only when control active");

        // Ek header detect ho to ek hi row; detect na hon to koi row nahi.
        std::vector<BoardLightingChannel> one = {channels[0], channels[1]};
        auto dash3 = buildNrgbDashboard(rig.selection, one, true,
                                        {"onboard"}, "Default", settings);
        int h3 = 0;
        for (const auto& r : dash3.devices)
            if (r.category == "argb-header") ++h3;
        CHECK(h3 == 1, "one detected header shows one row");
        auto dash4 = buildNrgbDashboard(rig.selection, {}, false, {},
                                        "Default", settings);
        int h4 = 0;
        for (const auto& r : dash4.devices)
            if (r.category == "argb-header") ++h4;
        CHECK(h4 == 0 && !dash4.headersStateText.empty(),
              "no detected headers, no header rows, honest line");

        // Safe mode panel fields bilkul blueprint walay, naam N/RGB.
        rig.selection.assessOwnership(mobo, OwnershipEvidence::VerifiedVendorOwned);
        auto dash5 = buildNrgbDashboard(rig.selection, channels, true, {},
                                        "Default", settings);
        const auto* smRow = rowFor(dash5, "Motherboard");
        CHECK(smRow && smRow->safeMode &&
                  smRow->safeModeTitle == "SAFE MODE — MSI CONFLICT",
              "safe mode title");
        CHECK(smRow && smRow->safeModeControl == "N/RGB control: Released",
              "safe mode control released line");
        CHECK(smRow && smRow->safeModeHardware ==
                           "Hardware status: Ownership conflict",
              "safe mode hardware line");
        CHECK(smRow && smRow->safeModeRestoration.rfind("RGB restoration: ", 0) == 0,
              "safe mode restoration line");
        CHECK(smRow && smRow->safeModeAction == "Check Again",
              "safe mode check again action");
        CHECK(smRow && !smRow->toggleEnabled && !smRow->rgbOn,
              "safe mode controls disabled");
        CHECK(dash5.systemStatus == "SAFE MODE", "top bar shows safe mode");
    }

    // 10. Mukammal dynamic list: jitne detect hon utne hi, extra kuch nahi.
    {
        // Keyboard/mouse detect na hon to screen par bilkul na aayen;
        // RAM detect ho tab bhi scope se bahar, screen par nahi.
        Logger logger;
        OwnershipManager ownership;
        DriverManager drivers(ownership, logger);
        drivers.addDriver(std::make_shared<MockDriver>());
        SelectionManager selection(ownership, drivers, logger);
        selection.registerDevices({
            make(mobo, "motherboard",
                 CompatibilityStatus::PartiallySupported, true),
            make("glorious-model-o-258a-0036", "mouse",
                 CompatibilityStatus::DetectedOnly, false, false),
            make("bloody-ms68-1956-ba11", "keyboard",
                 CompatibilityStatus::Unsupported, false, false),
            make("gskill-trident-z5-neo", "ram",
                 CompatibilityStatus::DetectedOnly, true, false),
            make("unknown-1234-5678", "unknown",
                 CompatibilityStatus::UnknownHardware, true, false),
        });
        std::vector<BoardLightingChannel> channels = {
            {"onboard", "Motherboard", "Hardware test pending", "laga hua hai"},
            {"argb1", "ARGB Header 1", "Hardware test pending", "Connected fan or strip can't be detected"},
            {"argb2", "ARGB Header 2", "Hardware test pending", "Connected fan or strip can't be detected"},
        };
        auto dash = buildNrgbDashboard(selection, channels, true, {},
                                       "Default", settings);
        CHECK(rowFor(dash, "Mouse") == nullptr &&
                  rowFor(dash, "Keyboard") == nullptr &&
                  rowFor(dash, "RAM") == nullptr &&
                  rowFor(dash, "Device") == nullptr,
              "undetected keyboard/mouse, ram and unknown never shown");
        CHECK(dash.totalCount == 3 && dash.selectedCount == 0,
              "counts only motherboard plus two detected headers");
        auto model = buildUiModel(selection, channels, true);
        CHECK(model.cards.size() == 1 &&
                  model.cards[0].displayName == "Motherboard",
              "ui model cards only detected devices");

        // Motherboard detect na ho to headers bhi extra nahi dikhte,
        // chahe channel list purani pari ho. Sirf mouse detect hai.
        SelectionManager selection2(ownership, drivers, logger);
        selection2.registerDevices({
            make(mobo, "motherboard",
                 CompatibilityStatus::PartiallySupported, false),
            make("glorious-model-o-258a-0036", "mouse",
                 CompatibilityStatus::DetectedOnly, true, false),
            make("bloody-ms68-1956-ba11", "keyboard",
                 CompatibilityStatus::Unsupported, false, false),
        });
        auto dash2 = buildNrgbDashboard(selection2, channels, true, {},
                                        "Default", settings);
        CHECK(dash2.devices.size() == 1 &&
                  dash2.devices[0].displayName == "Mouse" &&
                  dash2.totalCount == 1 && dash2.selectedCount == 0,
              "only detected mouse shown, no motherboard or header rows");
    }

    // A write-time exclusive-access conflict on the motherboard must be
    // isolated to that device; it must not trigger the global motherboard
    // safety halt or stop an unrelated GPU.
    {
        Rig rig;
        rig.mock->failDevice = mobo;
        CHECK(rig.selection.select(mobo, reason) &&
                  rig.selection.select(gpu, reason),
              "select motherboard and GPU before runtime conflict");
        CHECK(!rig.selection.applyEffect(mobo, settings, error) &&
                  rig.selection.safeMode(mobo) != nullptr &&
                  !rig.selection.isActive(mobo) &&
                  !rig.selection.controlHalted(),
              "motherboard exclusive-access conflict enters device-only safe mode");
        CHECK(rig.selection.applyEffect(gpu, settings, error),
              "GPU remains controllable after motherboard ownership conflict");
    }

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
