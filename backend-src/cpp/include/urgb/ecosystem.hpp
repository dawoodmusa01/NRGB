#pragma once
#include "urgb/effects_engine.hpp"
#include "urgb/types.hpp"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace urgb {

// v0.14.0 Universal RGB Ecosystem layer. Software-level sync/effects/
// designer/intelligence/conflict/profile-preset logic. It never writes
// hardware itself: it produces honest plans that only the existing
// verified driver path may execute. Unsupported devices are never
// shown as synchronized and never receive a write in a plan.

enum class EcoStatus { Verified, Compatible, DetectedOnly, Unsupported, Conflict, NotConnected };
const char* toString(EcoStatus s);
EcoStatus ecoStatusFrom(CompatibilityStatus s, bool present, bool conflict);

struct EcoDevice {
    std::string id, manufacturer, model, controller, category; // motherboard/argb/ram/peripheral
    EcoStatus status = EcoStatus::Unsupported;
    bool present = false;
    int ledCount = -1;                 // -1 unknown, never guessed
    std::vector<std::string> effects;  // capability-mapped effect names
    bool brightness = false, speed = false;
    std::string controlMethod, dependency, owner; // owner: us/vendor/unknown/none
    int latencyMs = 0;                 // known latency only; 0 = unknown/none
};
bool ecoMayWrite(const EcoDevice& d);  // Verified/Compatible+present only; Compatible still gated by caller SDK check
std::string ecoStatusLine(const EcoDevice& d);

// --- Advanced effects catalogue (capability-mapped, no fake claims) ---
struct EcoEffect { std::string name; EffectKind engineKind; bool multiColor; bool directional; };
const std::vector<EcoEffect>& ecoEffects(); // Static Rainbow Breathing ColorCycle Wave Pulse Spectrum Gradient Transition Comet Custom
const EcoEffect* findEcoEffect(const std::string& name);
// Effect a device can honestly run; empty string = not supported.
std::string mapEffectForDevice(const EcoDevice& d, const std::string& wanted);

// --- Synchronization engine ---
struct SyncGroup { std::string name; std::vector<std::string> deviceIds; };
struct SyncSettings {
    std::string effect = "Rainbow";
    std::vector<RgbColor> colors{{255,0,128},{0,128,255}};
    int brightness = 100, speed = 50;
    EffectDirection direction = EffectDirection::Forward;
    double phase = 0.0; // shared timeline phase 0..1
};
struct SyncPlanEntry {
    std::string deviceId, effect; bool willWrite = false, approximated = false;
    int brightness = 100, speed = 50; double phaseOffset = 0.0; std::string note;
};
struct SyncPlan { std::vector<SyncPlanEntry> entries; bool paused = false; std::string summary; };

class SyncEngine {
public:
    void setDevices(std::vector<EcoDevice> d) { devices_ = std::move(d); }
    const std::vector<EcoDevice>& devices() const { return devices_; }
    bool addGroup(SyncGroup g, std::string& error);
    bool removeGroup(const std::string& name);
    const std::vector<SyncGroup>& groups() const { return groups_; }
    void setGlobalSync(bool on) { global_ = on; }
    bool globalSync() const { return global_; }
    void pause() { paused_ = true; }
    void resume() { paused_ = false; }
    bool paused() const { return paused_; }
    // Preset groups: RAM+Motherboard, Fans+Strips, All Supported.
    std::vector<SyncGroup> presetGroups() const;
    // Plan for a group (empty name = global/all selected ids). Failed or
    // unsupported devices are isolated with a note; others still plan.
    SyncPlan plan(const std::string& groupName, const SyncSettings& s,
                  const std::vector<std::string>& selectedIds = {}) const;
    // Shared timeline: phase for a device incl. latency compensation.
    static double devicePhase(const SyncSettings& s, const EcoDevice& d, int64_t timeMs);
    // LED position mapping across different counts: position 0..1 -> index.
    static int ledIndexAt(double position01, int ledCount);
private:
    std::vector<EcoDevice> devices_;
    std::vector<SyncGroup> groups_;
    bool global_ = false, paused_ = false;
};

// --- Custom Effect Designer ---
struct ColorStop { double position = 0.0; RgbColor color{}; }; // 0..1
struct CustomEffect {
    std::string name;
    std::vector<ColorStop> stops;
    int speed = 50, brightness = 100;
    EffectDirection direction = EffectDirection::Forward;
};
bool validateCustomEffect(const CustomEffect& e, std::string& error);
RgbColor gradientAt(const CustomEffect& e, double position01);
// Lightweight preview frame (no heavy visualizer): n colours across stops.
std::vector<RgbColor> customPreview(const CustomEffect& e, int count, double phase01 = 0.0);
class CustomEffectStore {
public:
    explicit CustomEffectStore(std::filesystem::path file) : file_(std::move(file)) {}
    bool load(std::string& error);
    bool save(std::string& error) const;
    bool add(CustomEffect e, std::string& error);       // no overwrite
    bool rename(const std::string& from, const std::string& to, std::string& error);
    bool duplicate(const std::string& from, const std::string& to, std::string& error);
    bool remove(const std::string& name);
    const std::vector<CustomEffect>& all() const { return effects_; }
private:
    std::filesystem::path file_;
    std::vector<CustomEffect> effects_;
};

// --- Conflict manager summary (never terminates vendor software) ---
struct ConflictSummary { std::string deviceId, state, recovery; bool canRetry = false; };
ConflictSummary summarizeConflict(const EcoDevice& d, bool sdkAvailable);

// --- Advanced profile presets ---
struct EcoProfilePreset { std::string name; SyncSettings sync; std::string group; };
std::vector<EcoProfilePreset> ecoProfilePresets(); // Gaming Movie Work Idle
bool validateEcoProfile(const EcoProfilePreset& p, std::string& error);

// --- UI section model (Dashboard / Lighting Studio / Sync Center / Compatibility) ---
struct EcoSection { std::string title; std::vector<std::string> lines; };
std::vector<EcoSection> ecoUiSections(const std::vector<EcoDevice>& devices,
                                      const SyncEngine& sync);

} // namespace urgb
