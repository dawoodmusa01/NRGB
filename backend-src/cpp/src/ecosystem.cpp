#include "urgb/ecosystem.hpp"
#include "urgb/config.hpp"
#include "urgb/json.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace urgb {
const char* toString(EcoStatus s) {
    switch (s) {
        case EcoStatus::Verified: return "VERIFIED";
        case EcoStatus::Compatible: return "COMPATIBLE";
        case EcoStatus::DetectedOnly: return "DETECTED ONLY";
        case EcoStatus::Unsupported: return "UNSUPPORTED";
        case EcoStatus::Conflict: return "NOT VERIFIED";
        case EcoStatus::NotConnected: return "NOT VERIFIED";
    }
    return "UNSUPPORTED";
}
EcoStatus ecoStatusFrom(CompatibilityStatus s, bool present, bool conflict) {
    if (!present) return EcoStatus::NotConnected;
    if (conflict) return EcoStatus::Conflict;
    switch (s) {
        // PartiallySupported is the verified controller's legacy
        // spelling: its canonical label is VERIFIED and it may
        // receive commands (types.hpp), so it maps to Verified
        // here too. COMPATIBLE (board profile, no physical test)
        // stays Compatible and never receives a command.
        case CompatibilityStatus::Verified:
        case CompatibilityStatus::FullySupported:
        case CompatibilityStatus::PartiallySupported:
            return EcoStatus::Verified;
        case CompatibilityStatus::Compatible:
            return EcoStatus::Compatible;
        case CompatibilityStatus::DetectedOnly: return EcoStatus::DetectedOnly;
        case CompatibilityStatus::ConflictDetected: return EcoStatus::Conflict;
        default: return EcoStatus::Unsupported;
    }
}
bool ecoMayWrite(const EcoDevice& d) {
    // VERIFIED only, matching mayReceiveCommands(): a COMPATIBLE
    // device (identified, not physically verified) is never
    // planned a write, however good the profile looks.
    return d.present && d.status == EcoStatus::Verified &&
           d.owner != "vendor" && d.owner != "unknown";
}
std::string ecoStatusLine(const EcoDevice& d) {
    std::string s = d.manufacturer + " " + d.model + " [" + d.category + "] " + toString(d.status);
    if (!d.dependency.empty()) s += " - requires " + d.dependency;
    return s;
}

const std::vector<EcoEffect>& ecoEffects() {
    static const std::vector<EcoEffect> v = {
        {"Static", EffectKind::Static, false, false},
        {"Rainbow", EffectKind::Rainbow, false, true},
        {"Breathing", EffectKind::Breathing, true, false},
        {"Color Cycle", EffectKind::ColorCycle, true, false},
        {"Wave", EffectKind::Wave, true, true},
        {"Pulse", EffectKind::Pulse, true, false},
        {"Spectrum", EffectKind::Rainbow, false, true},
        {"Gradient", EffectKind::Gradient, true, true},
        {"Color Transition", EffectKind::ColorCycle, true, false},
        {"Comet", EffectKind::Meteor, true, true},
        {"Custom", EffectKind::Custom, true, true},
    };
    return v;
}
const EcoEffect* findEcoEffect(const std::string& name) {
    for (auto& e : ecoEffects()) if (e.name == name) return &e;
    return nullptr;
}
static std::string lower(std::string s){ for(char&c:s) c=char(std::tolower((unsigned char)c)); return s; }
std::string mapEffectForDevice(const EcoDevice& d, const std::string& wanted) {
    if (!findEcoEffect(wanted)) return "";
    for (auto& e : d.effects) if (lower(e) == lower(wanted)) return wanted;
    // Honest approximation only where the engine kind matches a listed effect.
    auto* want = findEcoEffect(wanted);
    for (auto& e : d.effects) {
        auto* have = findEcoEffect(e);
        if (have && have->engineKind == want->engineKind) return e;
    }
    return "";
}

bool SyncEngine::addGroup(SyncGroup g, std::string& error) {
    if (g.name.empty() || g.deviceIds.empty()) { error = "group needs a name and devices"; return false; }
    // A device listed twice would be planned (and counted) twice.
    std::sort(g.deviceIds.begin(), g.deviceIds.end());
    g.deviceIds.erase(std::unique(g.deviceIds.begin(), g.deviceIds.end()),
                      g.deviceIds.end());
    for (auto& x : groups_) if (x.name == g.name) { error = "group already exists"; return false; }
    for (auto& id : g.deviceIds) {
        bool found = false;
        for (auto& d : devices_) if (d.id == id) found = true;
        if (!found) { error = "unknown device in group: " + id; return false; }
    }
    groups_.push_back(std::move(g)); return true;
}
bool SyncEngine::removeGroup(const std::string& name) {
    auto it = std::remove_if(groups_.begin(), groups_.end(),
                             [&](const SyncGroup& g){ return g.name == name; });
    bool removed = it != groups_.end(); groups_.erase(it, groups_.end()); return removed;
}
std::vector<SyncGroup> SyncEngine::presetGroups() const {
    SyncGroup ram{"RAM + Motherboard", {}}, fans{"Fans + Strips", {}}, all{"All Supported Devices", {}};
    for (auto& d : devices_) {
        if (d.category == "ram" || d.category == "motherboard") ram.deviceIds.push_back(d.id);
        if (d.category == "argb" || d.category == "fan" || d.category == "strip") fans.deviceIds.push_back(d.id);
        if (ecoMayWrite(d)) all.deviceIds.push_back(d.id);
    }
    std::vector<SyncGroup> out;
    if (!ram.deviceIds.empty()) out.push_back(ram);
    if (!fans.deviceIds.empty()) out.push_back(fans);
    if (!all.deviceIds.empty()) out.push_back(all);
    return out;
}
double SyncEngine::devicePhase(const SyncSettings& s, const EcoDevice& d, int64_t timeMs) {
    double cyclesPerSec = 0.05 + (std::clamp(s.speed,0,100) / 100.0) * 0.95;
    double base = std::isfinite(s.phase) ? s.phase : 0.0;
    double p = base + (timeMs / 1000.0) * cyclesPerSec;
    if (d.latencyMs > 0) p += (d.latencyMs / 1000.0) * cyclesPerSec; // compensate known latency
    if (s.direction == EffectDirection::Reverse) p = -p;
    if (!std::isfinite(p)) return 0.0;
    p = std::fmod(p, 1.0); if (p < 0) p += 1.0; return p;
}
int SyncEngine::ledIndexAt(double pos, int ledCount) {
    if (ledCount <= 0 || !std::isfinite(pos)) return -1;
    return std::clamp(int(std::clamp(pos,0.0,1.0) * ledCount), 0, ledCount - 1);
}
SyncPlan SyncEngine::plan(const std::string& groupName, const SyncSettings& s,
                          const std::vector<std::string>& selectedIds) const {
    SyncPlan out; out.paused = paused_;
    std::vector<std::string> ids = selectedIds;
    if (!groupName.empty()) {
        ids.clear();
        bool found = false;
        for (auto& g : groups_) if (g.name == groupName) { ids = g.deviceIds; found = true; }
        if (!found) for (auto& g : presetGroups()) if (g.name == groupName) { ids = g.deviceIds; found = true; }
        if (!found) { out.summary = "Unknown sync group: " + groupName; return out; }
    } else if (ids.empty() && global_) {
        for (auto& d : devices_) ids.push_back(d.id);
    }
    // Duplicate ids (caller list or a group built before dedupe)
    // plan once: one device, one entry, one counted write.
    {
        std::vector<std::string> uniqueIds;
        for (auto& id : ids)
            if (std::find(uniqueIds.begin(), uniqueIds.end(), id) ==
                uniqueIds.end())
                uniqueIds.push_back(id);
        ids = std::move(uniqueIds);
    }
    int writes = 0;
    for (auto& id : ids) {
        SyncPlanEntry e; e.deviceId = id;
        const EcoDevice* d = nullptr;
        for (auto& x : devices_) if (x.id == id) d = &x;
        if (!d) { e.note = "device not connected - isolated"; out.entries.push_back(e); continue; }
        e.brightness = d->brightness ? std::clamp(s.brightness,0,100) : 100;
        e.speed = d->speed ? std::clamp(s.speed,0,100) : 50;
        e.phaseOffset = devicePhase(s, *d, 0);
        if (paused_) { e.note = "synchronization paused"; out.entries.push_back(e); continue; }
        if (!ecoMayWrite(*d)) {
            e.note = std::string("not synchronized - ") + toString(d->status) +
                     (d->dependency.empty() ? "" : " (requires " + d->dependency + ")");
            out.entries.push_back(e); continue;
        }
        std::string mapped = mapEffectForDevice(*d, s.effect);
        if (mapped.empty()) { e.note = "effect not supported on this device - isolated"; out.entries.push_back(e); continue; }
        e.effect = mapped; e.willWrite = true; ++writes;
        e.approximated = (mapped != s.effect) || !d->brightness || !d->speed;
        e.note = e.approximated ? "compatible approximation (device limitation disclosed)"
                                : "synchronized";
        out.entries.push_back(e);
    }
    out.summary = std::to_string(writes) + " of " + std::to_string(out.entries.size()) +
                  " device(s) will receive synchronized lighting";
    return out;
}

bool validateCustomEffect(const CustomEffect& e, std::string& error) {
    if (e.name.empty() || e.name.size() > 64) { error = "name required (max 64)"; return false; }
    if (e.stops.size() < 2 || e.stops.size() > 16) { error = "2-16 colour stops required"; return false; }
    for (auto& st : e.stops)
        if (!std::isfinite(st.position) || st.position < 0 ||
            st.position > 1) {
            error = "stop position 0..1";
            return false;
        }
    if (e.speed < 0 || e.speed > 100 || e.brightness < 0 || e.brightness > 100) {
        error = "speed/brightness 0..100"; return false;
    }
    return true;
}
RgbColor gradientAt(const CustomEffect& e, double pos) {
    if (e.stops.empty()) return {};
    auto stops = e.stops;
    // Non-finite stop positions would break the sort comparator's
    // ordering contract; treat them as 0.
    for (auto& st : stops)
        if (!std::isfinite(st.position)) st.position = 0.0;
    std::sort(stops.begin(), stops.end(), [](auto&a, auto&b){ return a.position < b.position; });
    pos = std::isfinite(pos) ? std::clamp(pos, 0.0, 1.0) : 0.0;
    if (pos <= stops.front().position) return stops.front().color;
    if (pos >= stops.back().position) return stops.back().color;
    for (size_t i = 1; i < stops.size(); ++i) if (pos <= stops[i].position) {
        double span = stops[i].position - stops[i-1].position;
        double t = span <= 0 ? 0 : (pos - stops[i-1].position) / span;
        return lerpColor(stops[i-1].color, stops[i].color, t);
    }
    return stops.back().color;
}
std::vector<RgbColor> customPreview(const CustomEffect& e, int count, double phase) {
    std::vector<RgbColor> out;
    // Preview bound: no real strip needs more, and an unbounded
    // count is an unbounded allocation.
    if (count <= 0 || count > 8192) return out;
    if (!std::isfinite(phase)) phase = 0.0;
    out.reserve(size_t(count));
    for (int i = 0; i < count; ++i) {
        double p = count == 1 ? 0 : double(i) / (count - 1);
        if (e.direction == EffectDirection::Reverse) p = 1 - p;
        p = std::fmod(p + phase, 1.0); if (p < 0) p += 1;
        out.push_back(scaleColor(gradientAt(e, p), std::clamp(e.brightness,0,100) / 100.0));
    }
    return out;
}
bool CustomEffectStore::add(CustomEffect e, std::string& error) {
    if (!validateCustomEffect(e, error)) return false;
    for (auto& x : effects_) if (x.name == e.name) { error = "custom effect already exists"; return false; }
    effects_.push_back(std::move(e)); return true;
}
bool CustomEffectStore::rename(const std::string& from, const std::string& to, std::string& error) {
    if (to.empty()) { error = "new name required"; return false; }
    for (auto& x : effects_) if (x.name == to) { error = "name already used"; return false; }
    for (auto& x : effects_) if (x.name == from) { x.name = to; return true; }
    error = "custom effect not found"; return false;
}
bool CustomEffectStore::duplicate(const std::string& from, const std::string& to, std::string& error) {
    for (auto& x : effects_) if (x.name == from) { CustomEffect c = x; c.name = to; return add(c, error); }
    error = "custom effect not found"; return false;
}
bool CustomEffectStore::remove(const std::string& name) {
    auto it = std::remove_if(effects_.begin(), effects_.end(),
                             [&](const CustomEffect& e){ return e.name == name; });
    bool r = it != effects_.end(); effects_.erase(it, effects_.end()); return r;
}
bool CustomEffectStore::save(std::string& error) const {
    Json::Array arr;
    for (auto& e : effects_) {
        Json::Array stops;
        for (auto& st : e.stops)
            stops.push_back(Json(Json::Object{{"position", Json(st.position)},
                                              {"color", Json(formatHexColor(st.color))}}));
        arr.push_back(Json(Json::Object{
            {"name", Json(e.name)}, {"speed", Json(e.speed)},
            {"brightness", Json(e.brightness)},
            {"direction", Json(std::string(toString(e.direction)))},
            {"stops", Json(std::move(stops))}}));
    }
    Json root(Json::Object{{"customEffects", Json(std::move(arr))}});
    return atomicWriteFile(file_, root.dump(2), error);
}
bool CustomEffectStore::load(std::string& error) {
    std::error_code ec;
    const auto fileSize = std::filesystem::file_size(file_, ec);
    if (!ec && fileSize > 1024 * 1024) {
        error = "custom effects file too large; nothing loaded";
        return false;
    }
    std::ifstream in(file_);
    if (!in) { effects_.clear(); return true; }
    std::stringstream ss; ss << in.rdbuf();
    Json root; std::string parseError;
    if (!Json::parse(ss.str(), root, parseError)) { error = "custom effects file corrupt: " + parseError; return false; }
    const Json* arr = root.find("customEffects");
    if (!arr || !arr->isArray()) { error = "custom effects file invalid"; return false; }
    if (arr->asArray().size() > 512) {
        error = "custom effects file has too many effects";
        return false;
    }
    auto percent = [](const Json* v, int fallback, int& target) {
        if (!v) { target = fallback; return true; }
        // Range before cast: int(1e20) is undefined behaviour.
        if (v->type() != Json::Type::Number ||
            !std::isfinite(v->asNumber()) || v->asNumber() < 0 ||
            v->asNumber() > 100 ||
            std::floor(v->asNumber()) != v->asNumber())
            return false;
        target = int(v->asNumber());
        return true;
    };
    std::vector<CustomEffect> loaded;
    for (auto& item : arr->asArray()) {
        if (!item.isObject()) {
            error = "custom effects file invalid: entry not object";
            return false;
        }
        CustomEffect e;
        if (auto* n = item.find("name")) e.name = n->asString();
        if (!percent(item.find("speed"), 50, e.speed) ||
            !percent(item.find("brightness"), 100, e.brightness)) {
            error = "custom effect \"" + e.name +
                    "\" has bad speed/brightness";
            return false;
        }
        if (auto* v = item.find("direction")) directionFromString(v->asString(), e.direction);
        if (auto* stops = item.find("stops"); stops && stops->isArray())
            for (auto& so : stops->asArray()) {
                ColorStop st;
                if (auto* pp = so.find("position")) st.position = pp->asNumber();
                if (auto* c = so.find("color")) parseHexColorExt(c->asString(), st.color);
                e.stops.push_back(st);
            }
        if (!validateCustomEffect(e, error)) return false;
        for (auto& x : loaded)
            if (x.name == e.name) {
                error = "custom effects file has duplicate \"" +
                        e.name + "\"";
                return false;
            }
        loaded.push_back(e);
    }
    effects_ = std::move(loaded); return true;
}

ConflictSummary summarizeConflict(const EcoDevice& d, bool sdkAvailable) {
    ConflictSummary c; c.deviceId = d.id;
    if (!d.present) { c.state = "NOT CONNECTED"; c.recovery = "Reconnect the device, then Check again."; c.canRetry = true; }
    else if (d.status == EcoStatus::Conflict || d.owner == "vendor") {
        c.state = "CONFLICT - vendor software owns this device";
        c.recovery = "Release lighting control inside the vendor app (N/RGB never closes it), then Check again and re-select.";
        c.canRetry = true;
    } else if (!d.dependency.empty() && !sdkAvailable) {
        c.state = "SDK unavailable - requires " + d.dependency;
        c.recovery = "Install/start " + d.dependency + ", then Check again.";
        c.canRetry = true;
    } else if (d.owner == "unknown") {
        c.state = "Unknown ownership - read-only safe mode";
        c.recovery = "Check again; if ownership is verified free, re-select the device.";
        c.canRetry = true;
    } else if (!ecoMayWrite(d)) {
        c.state = toString(d.status); c.recovery = "No verified control path yet; no commands are sent.";
    } else { c.state = "Ready"; c.recovery = ""; }
    return c;
}

std::vector<EcoProfilePreset> ecoProfilePresets() {
    auto mk = [](const char* n, const char* fx, int br, int sp, const char* g) {
        EcoProfilePreset p; p.name = n; p.group = g;
        p.sync.effect = fx; p.sync.brightness = br; p.sync.speed = sp; return p;
    };
    return { mk("Gaming","Rainbow",100,70,"All Supported Devices"),
             mk("Movie","Breathing",35,25,"All Supported Devices"),
             mk("Work","Static",70,0,"All Supported Devices"),
             mk("Idle","Color Cycle",45,20,"All Supported Devices") };
}
bool validateEcoProfile(const EcoProfilePreset& p, std::string& error) {
    if (p.name.empty()) { error = "profile name required"; return false; }
    if (!findEcoEffect(p.sync.effect)) { error = "unknown effect: " + p.sync.effect; return false; }
    if (p.sync.brightness < 0 || p.sync.brightness > 100 ||
        p.sync.speed < 0 || p.sync.speed > 100) { error = "brightness/speed 0..100"; return false; }
    return true;
}

std::vector<EcoSection> ecoUiSections(const std::vector<EcoDevice>& devices, const SyncEngine& sync) {
    EcoSection dash{"Dashboard", {}}, studio{"Lighting Studio", {}},
               center{"Sync Center", {}}, compat{"Compatibility Center", {}};
    for (auto& d : devices) {
        dash.lines.push_back(ecoStatusLine(d));
        compat.lines.push_back(ecoStatusLine(d) +
            (d.controller.empty() ? "" : " controller " + d.controller) +
            (d.controlMethod.empty() ? "" : " via " + d.controlMethod));
    }
    if (dash.lines.empty()) dash.lines.push_back("No devices detected");
    for (auto& e : ecoEffects()) studio.lines.push_back(e.name);
    center.lines.push_back(sync.globalSync() ? "Global Sync: on" : "Global Sync: off");
    center.lines.push_back(sync.paused() ? "Synchronization: paused" : "Synchronization: active");
    for (auto& g : sync.presetGroups())
        center.lines.push_back(g.name + ": " + std::to_string(g.deviceIds.size()) + " device(s)");
    for (auto& d : devices) if (!ecoMayWrite(d))
        center.lines.push_back("Not synchronized: " + d.manufacturer + " " + d.model +
                               " (" + toString(d.status) + ")");
    compat.lines.push_back("Currently works with ASUS motherboards only. Support for other motherboards is coming soon.");
    return {dash, studio, center, compat};
}
} // namespace urgb
