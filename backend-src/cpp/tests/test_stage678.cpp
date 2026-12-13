// Stage 6+7+8 tests: profiles, app settings/resource policy, pages
// view-model. Koi hardware write nahi, RAM test nahi — sab file system
// (temp dir) aur mock callbacks par hai.
#include "urgb/app_settings.hpp"
#include "urgb/pages.hpp"
#include "urgb/profiles.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;
namespace fs = std::filesystem;

static void writeRaw(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

static Profile sampleProfile(const std::string& name) {
    Profile p;
    p.name = name;
    DeviceProfileEntry mobo;
    mobo.selected = true;
    mobo.settings.effect = "rainbow";
    mobo.settings.brightness = 80;
    mobo.settings.speed = 40;
    p.devices["mobo-1"] = mobo;
    DeviceProfileEntry mouse;
    mouse.selected = false;
    mouse.settings.effect = "static";
    p.devices["mouse-1"] = mouse;
    return p;
}

struct MockDriver : IDriver {
    std::string name() const override { return "mock"; }
    bool probe(const DeviceRecord& d, std::string&) override {
        return mayReceiveCommands(d.status);
    }
    bool apply(const DeviceRecord&, const EffectSettings&, std::string&) override {
        return true;
    }
    bool restore(const DeviceRecord&, std::string&) override { return true; }
};

int main() {
    std::string error;
    fs::path dir = fs::temp_directory_path() / "nrgb-stage678-tests";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);

    // ---------- Stage 7: profiles ----------
    ProfileStore store(dir / "profiles");
    CHECK(store.ensureDefault(error), "ensureDefault creates Default");
    CHECK(store.defaultProfile() == "Default", "default profile is Default");
    CHECK(store.exists("Default"), "Default profile file exists");
    CHECK(!store.create("Default", error), "create existing profile refused");
    CHECK(store.create("Gaming", error), "create Gaming");
    CHECK(store.save(sampleProfile("Gaming"), error), "save Gaming settings");
    {
        Profile loaded; bool recovered = true;
        CHECK(store.load("Gaming", loaded, error, recovered) && !recovered,
              "load Gaming without recovery");
        CHECK(loaded.devices.size() == 2 &&
                  loaded.devices["mobo-1"].selected &&
                  loaded.devices["mobo-1"].settings.brightness == 80,
              "Gaming content round-trips");
    }
    CHECK(store.duplicate("Gaming", "Gaming Copy", error), "duplicate profile");
    CHECK(store.rename("Gaming Copy", "Work", error), "rename profile");
    CHECK(!store.exists("Gaming Copy") && store.exists("Work"), "rename moves file");
    CHECK(!store.rename("Work", "Gaming", error), "rename onto existing refused");
    CHECK(store.setDefault("Work", error) && store.defaultProfile() == "Work",
          "setDefault Work");
    CHECK(!store.remove("Work", error), "default profile delete refused");
    CHECK(store.rename("Work", "Office", error) &&
              store.defaultProfile() == "Office",
          "renaming default updates marker");
    CHECK(store.setDefault("Default", error), "default back to Default");
    CHECK(store.remove("Office", error) && !store.exists("Office"),
          "delete non-default profile");

    // Validation
    CHECK(!validateProfileName("../evil", error), "path traversal name refused");
    CHECK(!validateProfileName("", error), "empty name refused");
    CHECK(!validateProfileName("a/b", error), "slash in name refused");
    {
        Profile bad = sampleProfile("Bad");
        bad.devices["mobo-1"].settings.effect = "no-such-effect";
        CHECK(!validateProfileStrict(bad, error), "unknown effect refused");
        bad = sampleProfile("Bad");
        bad.devices["mobo-1"].settings.brightness = 101;
        CHECK(!validateProfileStrict(bad, error), "brightness 101 refused");
        bad = sampleProfile("Bad");
        bad.schemaVersion = 99;
        CHECK(!store.save(bad, error), "bad schema save refused");
    }

    // List + counts
    {
        std::vector<ProfileInfo> infos;
        std::vector<std::string> warnings;
        CHECK(store.list(infos, warnings, "Gaming"), "list profiles");
        bool gamingOk = false, defaultOk = false;
        for (const auto& i : infos) {
            if (i.name == "Gaming")
                gamingOk = i.isActive && i.deviceCount == 2 && i.selectedCount == 1;
            if (i.name == "Default") defaultOk = i.isDefault;
        }
        CHECK(gamingOk, "list Gaming active/counts");
        CHECK(defaultOk, "list Default marked default");
    }

    // Export / import
    fs::path exported = dir / "exported.json";
    CHECK(store.exportProfile("Gaming", exported, error), "export Gaming");
    {
        ProfileStore other(dir / "other-profiles");
        std::string imported;
        CHECK(other.importProfile(exported, false, imported, error) &&
                  imported == "Gaming",
              "import into empty store");
        CHECK(!other.importProfile(exported, false, imported, error),
              "import duplicate refused without overwrite");
        CHECK(other.importProfile(exported, true, imported, error),
              "import with overwrite allowed");
        writeRaw(dir / "junk.json", "{not json");
        CHECK(!other.importProfile(dir / "junk.json", true, imported, error),
              "import corrupt JSON refused");
        Profile bad = sampleProfile("BadImport");
        bad.devices["mobo-1"].settings.speed = 500;
        writeRaw(dir / "bad.json", ProfileManager::toJson(bad).dump(2));
        CHECK(!other.importProfile(dir / "bad.json", true, imported, error),
              "import invalid profile refused");
    }

    // Backup + corrupt recovery + repair
    {
        CHECK(store.backup("Gaming", error), "explicit backup");
        Profile v2 = sampleProfile("Gaming");
        v2.devices["mobo-1"].settings.brightness = 55;
        CHECK(store.save(v2, error), "save v2 (bak keeps previous)");
        writeRaw(dir / "profiles" / "Gaming.json", "corrupt!!!");
        Profile loaded; bool recovered = false;
        CHECK(store.load("Gaming", loaded, error, recovered) && recovered,
              "corrupt main recovers from backup");
        CHECK(loaded.devices["mobo-1"].settings.brightness == 80,
              "recovered content is previous valid version");
        bool repaired = false;
        CHECK(store.repairFromBackup("Gaming", repaired, error) && repaired,
              "repair rewrites main from backup");
        recovered = true;
        CHECK(store.load("Gaming", loaded, error, recovered) && !recovered,
              "after repair main file loads cleanly");
    }

    // Shutdown save plan: order + execution
    {
        ShutdownSavePlan plan = makeShutdownSavePlan("Gaming", true);
        CHECK(plan.steps.size() == 5 &&
                  plan.steps[0] == ShutdownStep::CancelQueuedWrites &&
                  plan.steps[1] == ShutdownStep::SaveActiveProfile &&
                  plan.steps[2] == ShutdownStep::SaveAppConfig &&
                  plan.steps[3] == ShutdownStep::ReleaseOwnership &&
                  plan.steps[4] == ShutdownStep::FlushLog,
              "shutdown plan order");
        std::vector<std::string> order;
        ShutdownCallbacks cb;
        cb.cancelQueuedWrites = [&] { order.push_back("cancel"); };
        cb.releaseOwnership = [&] { order.push_back("release"); };
        cb.flushLog = [&] { order.push_back("flush"); };
        ConfigManager configManager(dir / "config.json");
        AppConfig config;
        config.activeProfile = "Gaming";
        Profile gaming = sampleProfile("Gaming");
        ShutdownReport report = executeShutdownSave(plan, store, &gaming,
                                                    &configManager, &config, cb);
        CHECK(report.ok() && report.done.size() == 5, "shutdown execute all steps");
        CHECK(order.size() == 3 && order[0] == "cancel" && order[1] == "release" &&
                  order[2] == "flush",
              "shutdown callbacks in order");
        AppConfig loadedConfig; bool rec = false;
        CHECK(configManager.load(loadedConfig, error, rec) &&
                  loadedConfig.activeProfile == "Gaming",
              "shutdown saved config");
    }

    // Restart restore plan
    {
        Profile profile = sampleProfile("Gaming");
        profile.devices["ram-1"] = DeviceProfileEntry{true, EffectSettings{}};
        profile.devices["kb-1"] = DeviceProfileEntry{true, EffectSettings{}};
        profile.devices["gpu-1"] = DeviceProfileEntry{true, EffectSettings{}};
        profile.devices["fan-1"] = DeviceProfileEntry{true, EffectSettings{}};
        std::vector<DetectedDeviceSnapshot> detected = {
            {"mobo-1", "motherboard", "usb-hid",
             CompatibilityStatus::PartiallySupported, true,
             OwnershipEvidence::VerifiedFree},
            {"mouse-1", "mouse", "usb-hid", CompatibilityStatus::DetectedOnly,
             true, OwnershipEvidence::VerifiedFree},
            {"ram-1", "ram", "smbus", CompatibilityStatus::DetectedOnly, true,
             OwnershipEvidence::VerifiedFree},
            {"kb-1", "keyboard", "usb-hid", CompatibilityStatus::Unsupported,
             true, OwnershipEvidence::VerifiedFree},
            {"gpu-1", "gpu", "usb-hid", CompatibilityStatus::PartiallySupported,
             true, OwnershipEvidence::VerifiedVendorOwned},
            {"fan-1", "fan", "usb-hid", CompatibilityStatus::PartiallySupported,
             false, OwnershipEvidence::VerifiedFree},
        };
        RestartRestorePlan plan = buildRestartRestorePlan(profile, detected, true);
        CHECK(plan.steps.size() == 6 &&
                  plan.steps[0] == RestoreStep::Detect &&
                  plan.steps[2] == RestoreStep::ValidateProfile &&
                  plan.steps[3] == RestoreStep::RestoreSelection &&
                  plan.steps[4] == RestoreStep::OwnershipCheck &&
                  plan.steps[5] == RestoreStep::Apply,
              "restart plan order detect..apply");
        CHECK(plan.mayApply() && plan.applyCount() == 1,
              "only motherboard may apply");
        auto actionOf = [&](const std::string& id) {
            for (const auto& d : plan.decisions)
                if (d.deviceId == id) return d.action;
            return RestoreAction::SkipNotSelected;
        };
        CHECK(actionOf("mobo-1") == RestoreAction::Apply, "mobo apply");
        CHECK(actionOf("mouse-1") == RestoreAction::SkipNotSelected,
              "unselected mouse skipped");
        CHECK(actionOf("ram-1") == RestoreAction::SkipNotSelectable,
              "RAM never applies");
        CHECK(actionOf("kb-1") == RestoreAction::SkipNotSelectable,
              "unsupported keyboard never applies");
        CHECK(actionOf("gpu-1") == RestoreAction::SkipOwnership,
              "vendor-owned gpu skipped");
        CHECK(actionOf("fan-1") == RestoreAction::SkipNotPresent,
              "absent selected device pending");

        // Execute: ownership check before select before apply.
        std::vector<std::string> order;
        RestoreCallbacks cb;
        cb.ownershipCheck = [&](const std::string& id) {
            order.push_back("own:" + id);
            return OwnershipEvidence::VerifiedFree;
        };
        cb.select = [&](const std::string& id, std::string&) {
            order.push_back("select:" + id);
            return true;
        };
        cb.apply = [&](const std::string& id, const EffectSettings& s, std::string&) {
            order.push_back("apply:" + id);
            CHECK(s.brightness == 80, "apply uses profile settings");
            return true;
        };
        RestoreReport report = executeRestartRestore(plan, cb);
        CHECK(report.applied.size() == 1 && report.applied[0] == "mobo-1",
              "restore applies motherboard only");
        CHECK(order.size() == 3 && order[0] == "own:mobo-1" &&
                  order[1] == "select:mobo-1" && order[2] == "apply:mobo-1",
              "ownership check before select/apply");

        // Ownership badal jaye to apply nahi.
        cb.ownershipCheck = [](const std::string&) {
            return OwnershipEvidence::UnknownOwnership;
        };
        report = executeRestartRestore(plan, cb);
        CHECK(report.applied.empty(), "ownership change blocks apply");

        // Vendor app sirf chal raha ho to conflict nahi.
        std::vector<DetectedDeviceSnapshot> msiRunning = detected;
        msiRunning[0].ownership = OwnershipEvidence::VendorAppRunningOnly;
        CHECK(buildRestartRestorePlan(profile, msiRunning, true).applyCount() == 1,
              "vendor app running only is not a conflict");

        // Invalid profile: validation ke baad hi apply, yahan bilkul nahi.
        Profile invalid = profile;
        invalid.devices["mobo-1"].settings.brightness = 999;
        RestartRestorePlan badPlan =
            buildRestartRestorePlan(invalid, detected, true);
        CHECK(!badPlan.mayApply() && badPlan.applyCount() == 0,
              "invalid profile may not apply");
        int callbackCount = 0;
        RestoreCallbacks counting;
        counting.ownershipCheck = [&](const std::string&) {
            ++callbackCount;
            return OwnershipEvidence::VerifiedFree;
        };
        counting.apply = [&](const std::string&, const EffectSettings&,
                             std::string&) {
            ++callbackCount;
            return true;
        };
        executeRestartRestore(badPlan, counting);
        CHECK(callbackCount == 0, "invalid profile runs no callbacks");

        // Auto-load band ho to bhi apply nahi.
        CHECK(!buildRestartRestorePlan(profile, detected, false).mayApply(),
              "auto-load off blocks apply");
    }

    // ---------- Stage 6+8: settings + resource policy ----------
    {
        AppSettings defaults = defaultAppSettings();
        CHECK(!defaults.startWithWindows && !defaults.startMinimized &&
                  !defaults.backgroundMode && !defaults.minimizeToTray,
              "Dawood ka order: startup/tray default OFF, optional");
        CHECK(defaults.automaticDetection &&
                  defaults.automaticProfileLoading,
              "settings defaults sane");
        CHECK(validateAppSettings(defaults, error), "defaults validate");

        AppSettings messy = defaults;
        messy.pollingIntervalMs = 10;
        messy.animationFpsCap = 500;
        messy.logLevel = "bogus";
        messy.backgroundMode = true;
        messy.minimizeToTray = false;
        CHECK(normalizeAppSettings(messy), "normalize reports change");
        CHECK(messy.pollingIntervalMs == kMinPollingIntervalMs,
              "polling minimum enforced");
        CHECK(messy.animationFpsCap == kMaxAnimationFps, "fps cap enforced");
        CHECK(messy.logLevel == "info", "bad log level falls back to info");
        CHECK(!messy.minimizeToTray && !messy.backgroundMode,
              "tray zabardasti ON nahi, background khud off");

        AppSettingsManager manager(dir / "settings.json");
        AppSettings loaded; bool recovered = false, usedDefaults = false;
        CHECK(manager.load(loaded, error, recovered, usedDefaults) && usedDefaults,
              "missing settings file gives defaults");
        AppSettings custom = defaults;
        custom.startWithWindows = true;
        custom.startMinimized = true;
        custom.minimizeToTray = true;
        custom.backgroundMode = true;
        custom.pollingIntervalMs = 3000;
        custom.animationFpsCap = 24;
        custom.eventDriven = false;
        custom.logLevel = "debug";
        custom.activeProfile = "Gaming";
        CHECK(manager.save(custom, error), "save custom settings");
        CHECK(manager.load(loaded, error, recovered, usedDefaults) &&
                  !usedDefaults && loaded.startWithWindows &&
                  loaded.backgroundMode && loaded.pollingIntervalMs == 3000 &&
                  loaded.animationFpsCap == 24 && !loaded.eventDriven &&
                  loaded.logLevel == "debug" && loaded.activeProfile == "Gaming",
              "settings round-trip incl. new fields");
        // Purana ConfigManager bhi ye file parh sakay (shared fields).
        ConfigManager oldReader(dir / "settings.json");
        AppConfig oldConfig; bool oldRec = false;
        CHECK(oldReader.load(oldConfig, error, oldRec) &&
                  oldConfig.startWithWindows && oldConfig.activeProfile == "Gaming",
              "old config reader still parses settings file");
        // Corrupt recovery: doosri save .bak banati hai, phir main kharab.
        custom.pollingIntervalMs = 4000;
        CHECK(manager.save(custom, error), "second save creates backup");
        writeRaw(dir / "settings.json", "garbage");
        CHECK(manager.load(loaded, error, recovered, usedDefaults) && recovered &&
                  loaded.pollingIntervalMs == 3000,
              "corrupt settings recover from backup");
        AppSettings reset;
        CHECK(manager.reset(reset, error) && !reset.startWithWindows &&
                  !reset.minimizeToTray && !reset.startMinimized &&
                  !reset.backgroundMode &&
                  reset.pollingIntervalMs == defaults.pollingIntervalMs,
              "reset restores defaults (startup/tray OFF)");

        // Start-with-Windows plan + startup mode
        AppSettings s = defaults;  // default OFF: register nahi hoga
        StartWithWindowsPlan off = planStartWithWindows(s, "C:\\NRGB\\NRGB.exe");
        CHECK(!off.shouldRegister && off.complete(), "startup plan off");
        s.startWithWindows = true;
        s.startMinimized = true;
        s.minimizeToTray = true;
        StartWithWindowsPlan on = planStartWithWindows(s, "C:\\NRGB\\NRGB.exe");
        CHECK(on.shouldRegister && on.valueName == "N/RGB" && on.complete() &&
                  on.command.find("--minimized") != std::string::npos,
              "startup plan on with minimized flag");
        CHECK(!planStartWithWindows(s, "").complete(),
              "startup plan without exe path incomplete");
        CHECK(startupWindowMode(s) == StartupWindowMode::HiddenToTray,
              "start minimized + tray hides to tray");
        s.minimizeToTray = false;
        CHECK(startupWindowMode(s) == StartupWindowMode::Minimized,
              "start minimized without tray is minimized");
        CHECK(startupWindowMode(defaults) == StartupWindowMode::Normal,
              "default startup normal window, tray nahi");

        // Resource policy
        CHECK(animationFrameIntervalMs(30) == 34, "30fps frame interval ceil");
        CHECK(animationFrameIntervalMs(60) == 17, "60fps frame interval ceil");
        AppSettings pol = defaults;  // event-driven, polling 2000, fps 30
        ResourcePolicy visible = resourcePolicy(pol, true, true);
        CHECK(visible.pollingEnabled && visible.eventDriven &&
                  visible.pollingIntervalMs >= kBackgroundPollingIntervalMs,
              "event-driven polling is slow fallback");
        CHECK(visible.animationFpsCap == 30 &&
                  visible.animationFrameIntervalMs == 34,
              "visible animation uses fps cap");
        ResourcePolicy hidden = resourcePolicy(pol, false, true);
        CHECK(hidden.animationFpsCap == 0 && hidden.animationFrameIntervalMs == 0,
              "hidden window stops animation timer");
        ResourcePolicy idle = resourcePolicy(pol, true, false);
        CHECK(idle.animationFpsCap == 0, "no animation stops timer");
        pol.eventDriven = false;
        pol.pollingIntervalMs = 1000;
        ResourcePolicy polling = resourcePolicy(pol, true, true);
        CHECK(polling.pollingIntervalMs == 1000, "polling mode uses interval");
        ResourcePolicy pollingHidden = resourcePolicy(pol, false, true);
        CHECK(pollingHidden.pollingIntervalMs >= kBackgroundPollingIntervalMs,
              "hidden polling slows down");
        pol.automaticDetection = false;
        CHECK(!resourcePolicy(pol, true, true).pollingEnabled,
              "auto detection off disables polling");

        LogLevel level;
        CHECK(parseLogLevel("WARN", level) && level == LogLevel::Warning,
              "log level parse warn");
        CHECK(!parseLogLevel("loud", level), "log level parse rejects junk");

        // Idle benchmark: sirf naapa gaya waqt, koi target claim nahi.
        long long sink = 0;
        IdleBenchmarkResult bench = benchmarkIdleWork(50, [&](int i) {
            for (int j = 0; j < 100; ++j) sink += i + j;
        });
        CHECK(bench.iterations == 50 && bench.totalMs >= 0 &&
                  bench.averageMs >= 0 && bench.minMs <= bench.maxMs,
              "benchmark measures frame work");
        CHECK(bench.note.find("dawa nahi") != std::string::npos,
              "benchmark makes no target claim");
        CHECK(benchmarkIdleWork(0, [](int) {}).iterations == 1,
              "benchmark iterations clamped to at least 1");
        (void)sink;
    }

    // ---------- Stage 6: pages view-model ----------
    {
        const auto& descriptors = pageDescriptors();
        CHECK(descriptors.size() == 8, "eight page models");
        bool sectionsOk = true;
        for (const auto& d : descriptors)
            if (d.sidebarSection != "Home" && d.sidebarSection != "Settings")
                sectionsOk = false;
        CHECK(sectionsOk, "pages stay inside Home/Settings sidebar layout");

        NrgbDashboard dash;
        dash.systemStatus = "All Systems OK";
        dash.systemStatusSub = "RGB Controller Ready";
        dash.activeProfile = "Gaming";
        dash.currentEffect = "rainbow";
        dash.brightness = 75;
        dash.speed = 40;
        NrgbDeviceRow mobo;
        mobo.key = "mobo-1"; mobo.displayName = "Motherboard";
        mobo.category = "motherboard"; mobo.toggleOn = true;
        mobo.toggleEnabled = true; mobo.rgbOn = true;
        mobo.state = DeviceUiState::ControlActive;
        NrgbDeviceRow kb;
        kb.key = "kb-1"; kb.displayName = "Keyboard"; kb.category = "keyboard";
        kb.state = DeviceUiState::Unsupported;
        dash.devices = {mobo, kb};
        for (int i = 1; i <= 2; ++i) {  // sirf 2 headers detect hue
            NrgbDeviceRow h;
            h.key = "argb" + std::to_string(i);
            h.displayName = "ARGB Header " + std::to_string(i);
            h.category = "argb-header";
            dash.devices.push_back(h);
        }
        dash.totalCount = (int)dash.devices.size();
        dash.selectedCount = 1;
        dash.effects = {"rainbow", "static", "off"};

        DashboardPage dashboard = buildDashboardPage(dash);
        CHECK(dashboard.appName == "N/RGB" &&
                  dashboard.sidebar ==
                      std::vector<std::string>({"Home", "Settings", "About"}),
              "dashboard keeps N/RGB name and sidebar");
        CHECK(dashboard.detectedCount == 4 && dashboard.selectedCount == 1 &&
                  dashboard.activeCount == 1 && dashboard.unsupportedCount == 1 &&
                  dashboard.detectedHeaderCount == 2,
              "dashboard counts honest");
        CHECK(dashboard.quickBrightness == 75 &&
                  dashboard.activeProfile == "Gaming",
              "dashboard profile + quick brightness");

        DevicesPage devices = buildDevicesPage(dash);
        CHECK(devices.rows.size() == 4 && devices.selectedCount == 1,
              "devices page rows");
        LightingPage lighting = buildLightingPage(dash);
        CHECK(lighting.canApply && lighting.currentEffect == "rainbow" &&
                  lighting.brightness == 75,
              "lighting page can apply with selection");
        dash.selectedCount = 0;
        CHECK(!buildLightingPage(dash).canApply,
              "lighting cannot apply without selection");

        DeviceRecord moboRec;
        moboRec.id = "mobo-1"; moboRec.category = "motherboard";
        moboRec.present = true; moboRec.effects = {"rainbow", "static"};
        DeviceRecord absentRec = moboRec;
        absentRec.id = "gpu-1"; absentRec.present = false;
        EffectsPage effects = buildEffectsPage("rainbow", {moboRec, absentRec});
        bool rainbowOk = false, waveOk = false;
        for (const auto& e : effects.effects) {
            if (e.name == "rainbow")
                rainbowOk = e.isCurrent && e.supportedDeviceCount == 1 &&
                            e.displayName == "Rainbow";
            if (e.name == "wave") waveOk = e.supportedDeviceCount == 0;
        }
        CHECK(rainbowOk, "effects page current + supported count (present only)");
        CHECK(waveOk, "unverified effect shows zero support");

        ProfilesPage profiles = buildProfilesPage(store, "Gaming");
        CHECK(profiles.activeProfile == "Gaming" &&
                  profiles.defaultProfile == "Default" &&
                  profiles.profiles.size() >= 2,
              "profiles page from store");

        // Compatibility: generic naam, model naam kabhi nahi.
        Logger logger;
        OwnershipManager ownership;
        DriverManager drivers(ownership, logger);
        drivers.addDriver(std::make_shared<MockDriver>());
        SelectionManager selection(ownership, drivers, logger);
        DeviceRecord secret = moboRec;
        secret.model = "SecretModelXYZ";
        secret.manufacturer = "SecretBrand";
        secret.status = CompatibilityStatus::PartiallySupported;
        DeviceRecord ram;
        ram.id = "ram-1"; ram.category = "ram"; ram.connection = "smbus";
        ram.model = "SecretRAM";
        ram.status = CompatibilityStatus::DetectedOnly;
        selection.registerDevices({secret, ram});
        CompatibilityPage compat = buildCompatibilityPage(selection);
        // Sirf detect hua motherboard dikhta hai; RAM scope se bahar hai,
        // screen par bilkul nahi aati.
        bool genericOk = compat.rows.size() == 1;
        for (const auto& row : compat.rows) {
            if (row.displayName.find("Secret") != std::string::npos) genericOk = false;
            if (row.category == "motherboard" && row.displayName != "Motherboard")
                genericOk = false;
            if (row.category == "ram") genericOk = false;
        }
        CHECK(genericOk, "compatibility generic names, only detected, ram hidden");
        CHECK(compat.supportedCount == 1 && compat.unsupportedCount == 0,
              "compatibility counts only shown devices");

        // Settings page rows + apply
        AppSettings settings = defaultAppSettings();
        SettingsPage settingsPage = buildSettingsPage(settings);
        CHECK(settingsPage.rows.size() == 10 &&
                  settingsPage.resetLabel == "Reset Settings",
              "settings page rows + reset");
        SettingRow toggle;
        toggle.key = "startWithWindows"; toggle.boolValue = true;
        CHECK(applySettingRow(settings, toggle, error) && settings.startWithWindows,
              "apply toggle setting");
        SettingRow number;
        number.key = "pollingIntervalMs"; number.intValue = 100;
        CHECK(!applySettingRow(settings, number, error),
              "polling below minimum refused in settings page");
        number.intValue = 5000;
        CHECK(applySettingRow(settings, number, error) &&
                  settings.pollingIntervalMs == 5000,
              "apply polling setting");
        SettingRow choice;
        choice.key = "logLevel"; choice.textValue = "error";
        CHECK(applySettingRow(settings, choice, error) &&
                  settings.logLevel == "error",
              "apply log level setting");
        SettingRow unknown;
        unknown.key = "nope";
        CHECK(!applySettingRow(settings, unknown, error), "unknown setting refused");

        // Logs page parse + cap
        std::vector<std::string> lines = {
            "2026-12-12 11:43:01 [INFO] [profiles] Gaming load ho gaya",
            "2026-12-12 11:43:02 [WARN] [selection] RAM select band hai",
            "plain line bina format ke",
        };
        LogsPage logs = buildLogsPage(lines, 200);
        CHECK(logs.rows.size() == 3 && logs.totalLines == 3, "logs page rows");
        CHECK(logs.rows[0].level == "INFO" && logs.rows[0].module == "profiles" &&
                  logs.rows[0].message == "Gaming load ho gaya" &&
                  logs.rows[0].timestamp == "2026-12-12 11:43:01",
              "log line parsed");
        CHECK(logs.rows[2].message == "plain line bina format ke",
              "unformatted log line kept as message");
        LogsPage capped = buildLogsPage(lines, 2);
        CHECK(capped.rows.size() == 2 && capped.totalLines == 3 &&
                  capped.rows[0].level == "WARN",
              "logs page keeps tail only");
    }

    fs::remove_all(dir, ec);
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
