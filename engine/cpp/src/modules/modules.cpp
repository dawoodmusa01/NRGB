// Capability tables are declared intent, not verified support: every entry
// is PendingCapture (or Unsupported where we do not even intend it) until
// our own captures prove otherwise. Identities are family-level generic
// because the catalogue available to this staging lists model families, not
// a confirmed exact unit -- so isExact() is false and writes refuse.
#include "urgb/modules/peripherals/modules.hpp"

namespace nrgb::peripherals {
namespace {

DeviceIdentity genericIdentity(const char* vendor, const char* family) {
    DeviceIdentity id;
    id.vendor = vendor;
    id.family = family;
    id.model.clear();
    id.vid = 0;
    id.pid = 0;
    id.usbIdsConfirmed = false;
    id.confidence = IdentityConfidence::GenericFamilyOnly;
    return id;
}

ModeCap mode(ModeKind kind, bool usesSpeed = false, bool usesDirection = false) {
    ModeCap m;
    m.mode = kind;
    m.support = Support::PendingCapture;
    m.usesSpeed = usesSpeed;
    m.usesDirection = usesDirection;
    return m;
}

ZoneCap zone(const char* id, const char* label) {
    ZoneCap z;
    z.id = id;
    z.label = label;
    z.support = Support::PendingCapture;
    return z;
}

ModuleConfig baseConfig(DeviceIdentity identity, Capabilities caps) {
    ModuleConfig config;
    config.identity = std::move(identity);
    config.capabilities = std::move(caps);
    // colourTemplate / modeTemplate stay empty, gate stays closed,
    // backupTaken / ownerPresent stay false. That is the shipped state.
    return config;
}

}  // namespace

// --- Glorious Model O (Sinowealth family): owner's mouse, RGB only --------
ModuleConfig GloriousModelO::defaultConfig() {
    Capabilities caps;
    caps.deviceClass = "mouse";
    caps.zones = {zone("body", "Mouse body lighting (zone split pending capture)")};
    caps.modes = {mode(ModeKind::Off), mode(ModeKind::Static),
                  mode(ModeKind::Breathing, /*usesSpeed=*/true),
                  mode(ModeKind::SpectrumCycle, /*usesSpeed=*/true)};
    caps.brightness = Support::PendingCapture;
    caps.speed = Support::PendingCapture;
    caps.direction = Support::Unsupported;  // no direction intent on a mouse body zone
    caps.channelOrder = ChannelOrder::Rgb;
    caps.channelOrderSupport = Support::PendingCapture;
    caps.perLedKnown = false;
    // Onboard profile storage is assumed: a lighting write may persist.
    caps.profilePersistenceRisk = true;
    caps.requiresBackupBeforeFirstWrite = true;
    caps.requiresOwnerPresent = true;
    return baseConfig(genericIdentity("Glorious", "Model O / O- (Sinowealth family)"),
                      std::move(caps));
}
GloriousModelO::GloriousModelO() : PeripheralModule(defaultConfig()) {}

// --- Logitech --------------------------------------------------------------
ModuleConfig LogitechModule::defaultConfig() {
    Capabilities caps;
    caps.deviceClass = "keyboard/mouse/headset";
    caps.zones = {zone("main", "Main lighting zone (per-device split pending capture)")};
    caps.modes = {mode(ModeKind::Off), mode(ModeKind::Static),
                  mode(ModeKind::Breathing, /*usesSpeed=*/true),
                  mode(ModeKind::SpectrumCycle, /*usesSpeed=*/true),
                  mode(ModeKind::Wave, /*usesSpeed=*/true, /*usesDirection=*/true)};
    caps.brightness = Support::PendingCapture;
    caps.speed = Support::PendingCapture;
    caps.direction = Support::PendingCapture;
    caps.channelOrderSupport = Support::PendingCapture;
    caps.perLedKnown = false;
    caps.profilePersistenceRisk = true;  // unknown counts as risky
    caps.requiresBackupBeforeFirstWrite = true;
    caps.requiresOwnerPresent = true;
    return baseConfig(genericIdentity("Logitech", "G-series peripherals"), std::move(caps));
}
LogitechModule::LogitechModule() : PeripheralModule(defaultConfig()) {}

// --- SteelSeries -----------------------------------------------------------
ModuleConfig SteelSeriesModule::defaultConfig() {
    Capabilities caps;
    caps.deviceClass = "mouse/keyboard/headset";
    caps.zones = {zone("main", "Main lighting zone (per-device split pending capture)")};
    caps.modes = {mode(ModeKind::Off), mode(ModeKind::Static),
                  mode(ModeKind::Breathing, /*usesSpeed=*/true),
                  mode(ModeKind::SpectrumCycle, /*usesSpeed=*/true),
                  mode(ModeKind::Wave, /*usesSpeed=*/true, /*usesDirection=*/true)};
    caps.brightness = Support::PendingCapture;
    caps.speed = Support::PendingCapture;
    caps.direction = Support::PendingCapture;
    caps.channelOrderSupport = Support::PendingCapture;
    caps.perLedKnown = false;
    caps.profilePersistenceRisk = true;
    caps.requiresBackupBeforeFirstWrite = true;
    caps.requiresOwnerPresent = true;
    return baseConfig(genericIdentity("SteelSeries", "Aerox/Rival/Arctis-class peripherals"),
                      std::move(caps));
}
SteelSeriesModule::SteelSeriesModule() : PeripheralModule(defaultConfig()) {}

// --- HyperX ----------------------------------------------------------------
ModuleConfig HyperXModule::defaultConfig() {
    Capabilities caps;
    caps.deviceClass = "keyboard/mouse/microphone/mousemat";
    caps.zones = {zone("main", "Main lighting zone (per-device split pending capture)")};
    caps.modes = {mode(ModeKind::Off), mode(ModeKind::Static),
                  mode(ModeKind::Breathing, /*usesSpeed=*/true),
                  mode(ModeKind::SpectrumCycle, /*usesSpeed=*/true),
                  mode(ModeKind::Wave, /*usesSpeed=*/true, /*usesDirection=*/true)};
    caps.brightness = Support::PendingCapture;
    caps.speed = Support::PendingCapture;
    caps.direction = Support::PendingCapture;
    caps.channelOrderSupport = Support::PendingCapture;
    caps.perLedKnown = false;
    caps.profilePersistenceRisk = true;
    caps.requiresBackupBeforeFirstWrite = true;
    caps.requiresOwnerPresent = true;
    return baseConfig(genericIdentity("HyperX", "Alloy/Pulsefire/QuadCast-class peripherals"),
                      std::move(caps));
}
HyperXModule::HyperXModule() : PeripheralModule(defaultConfig()) {}

// --- Redragon --------------------------------------------------------------
ModuleConfig RedragonModule::defaultConfig() {
    Capabilities caps;
    caps.deviceClass = "mouse/keyboard";
    caps.zones = {zone("main", "Main lighting zone (per-device split pending capture)")};
    caps.modes = {mode(ModeKind::Off), mode(ModeKind::Static),
                  mode(ModeKind::Breathing, /*usesSpeed=*/true),
                  mode(ModeKind::SpectrumCycle, /*usesSpeed=*/true)};
    caps.brightness = Support::PendingCapture;
    caps.speed = Support::PendingCapture;
    caps.direction = Support::Unsupported;  // no direction intent declared
    caps.channelOrderSupport = Support::PendingCapture;
    caps.perLedKnown = false;
    caps.profilePersistenceRisk = true;
    caps.requiresBackupBeforeFirstWrite = true;
    caps.requiresOwnerPresent = true;
    return baseConfig(genericIdentity("Redragon", "M-series mouse / keyboard peripherals"),
                      std::move(caps));
}
RedragonModule::RedragonModule() : PeripheralModule(defaultConfig()) {}

std::vector<std::unique_ptr<PeripheralModule>> makeAllModules() {
    std::vector<std::unique_ptr<PeripheralModule>> modules;
    modules.push_back(std::make_unique<GloriousModelO>());
    modules.push_back(std::make_unique<LogitechModule>());
    modules.push_back(std::make_unique<SteelSeriesModule>());
    modules.push_back(std::make_unique<HyperXModule>());
    modules.push_back(std::make_unique<RedragonModule>());
    return modules;
}

}  // namespace nrgb::peripherals
