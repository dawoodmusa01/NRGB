// AppSession + typed errors + AppSettings LED counts (2026-12-14).
// Software proof only; no hardware is touched.
#include "urgb/app_session.hpp"
#include "urgb/app_settings.hpp"
#include "urgb/errors.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace urgb;
namespace fs = std::filesystem;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

int main() {
    // --- Typed errors ---
    std::string formatted =
        formatError(ErrorCode::ControllerNotFound, "0B05:19AF");
    CHECK(formatted.rfind("[controller-not-found] ", 0) == 0,
          "formatError carries slug");
    CHECK(parseErrorCode(formatted) == ErrorCode::ControllerNotFound,
          "parseErrorCode round-trips");
    CHECK(parseErrorCode("plain prose") == ErrorCode::Unknown,
          "prose has no typed code");
    CHECK(englishReason(formatted) ==
              "The motherboard RGB controller was not found.",
          "typed reason is clean English");
    CHECK(englishReason(formatError(ErrorCode::NoChannelSelected)) ==
              "No lighting channel is selected, so nothing was sent.",
          "typed no-channel reason");
    // Legacy prose still maps through the one shared fallback.
    CHECK(englishReason("motherboard lighting controller nahi mila") ==
              "The motherboard RGB controller was not found.",
          "legacy Roman Urdu maps");
    CHECK(englishReason("profile pehle se maujood hai") ==
              "A profile with that name already exists.",
          "legacy profile shape maps");
    CHECK(englishReason("win32 error 31 while writing").find(
              "error 31") != std::string::npos,
          "legacy win32 code kept");
    CHECK(englishReason(formatError(ErrorCode::PlatformError,
                                    "win32 error 5"))
                  .find("error 5") != std::string::npos,
          "typed platform code kept");
    CHECK(englishReason("halted | restoration: confirmed")
                  .find("restoration: Confirmed") != std::string::npos,
          "restoration suffix preserved");
    CHECK(englishReason("Some plain English failure.") ==
              "Some plain English failure.",
          "plain English passes through");

    // --- Embedded records / database load ---
    DeviceRecord mobo = embeddedMotherboardRecord();
    CHECK(mobo.id == "asus-board-lighting-0b05-19af" &&
              mobo.status == CompatibilityStatus::Verified,
          "embedded motherboard VERIFIED");
    bool hasCustom = false;
    for (const auto& e : mobo.effects)
        if (e == "custom") hasCustom = true;
    CHECK(hasCustom, "embedded motherboard lists custom");
    CHECK(embeddedMouseRecord().status ==
              CompatibilityStatus::DetectedOnly,
          "embedded mouse detected-only");
    CHECK(embeddedKeyboardRecord().status ==
              CompatibilityStatus::Unsupported,
          "embedded keyboard unsupported");

    fs::path tmp = fs::temp_directory_path() / "nrgb-app-session-test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp);
    DeviceDatabase db;
    // Relative candidates (data/device-database.json) must not find
    // the repo copy from the build directory.
    fs::path oldCwd = fs::current_path();
    fs::current_path(tmp);
    DatabaseLoadResult loaded = loadDeviceDatabase(db, tmp);
    fs::current_path(oldCwd);
    CHECK(!loaded.fromFile, "no database file beside empty dir");
    CHECK(loaded.motherboardId == "asus-board-lighting-0b05-19af",
          "embedded motherboard id used");
    bool sawMouse = false, sawKeyboard = false;
    for (const auto& d : db.devices()) {
        if (d.category == "mouse") sawMouse = true;
        if (d.category == "keyboard") sawKeyboard = true;
    }
    CHECK(sawMouse && sawKeyboard, "embedded records guaranteed");

    // --- OEM filler strings ---
    CHECK(isOemFillerString("To be filled by O.E.M."), "OEM filler");
    CHECK(isOemFillerString("  Default String "), "default string");
    CHECK(isOemFillerString(""), "empty is filler");
    CHECK(!isOemFillerString("ASUSTeK COMPUTER INC."), "real maker");
    CHECK(!isOemFillerString("TUF GAMING B850M-E WIFI"), "real model");

    // --- AppSettings LED counts ---
    AppSettings s;
    CHECK(headerLedCountFor(s, "argb1") == 60, "LED count default 60");
    s.headerLedCounts["argb1"] = 84;
    s.headerLedCounts["argb2"] = 999;
    normalizeAppSettings(s);
    CHECK(headerLedCountFor(s, "argb1") == 84, "LED count stored");
    CHECK(headerLedCountFor(s, "argb2") == 120, "LED count clamped");
    std::string error;
    CHECK(validateAppSettings(s, error), "valid LED counts pass");
    s.headerLedCounts["argb3"] = 0;
    CHECK(!validateAppSettings(s, error), "zero LED count refused");
    s.headerLedCounts.erase("argb3");

    AppSettingsManager manager(tmp / "nrgb-settings.json");
    CHECK(manager.save(s, error), "settings save with LED counts");
    AppSettings back;
    bool recovered = false, defaults = false;
    CHECK(manager.load(back, error, recovered, defaults),
          "settings load");
    CHECK(back.headerLedCounts == s.headerLedCounts,
          "LED counts round-trip");
    // Old settings file without the key still loads (defaults).
    {
        std::ofstream out(tmp / "old.json");
        out << "{\"schemaVersion\":1,\"activeProfile\":\"Default\"}";
    }
    AppSettingsManager oldManager(tmp / "old.json");
    AppSettings old;
    CHECK(oldManager.load(old, error, recovered, defaults) &&
              old.headerLedCounts.empty(),
          "old settings file loads, no LED counts");
    fs::remove_all(tmp, ec);

    std::printf("app-session checks=%d failures=%d\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
