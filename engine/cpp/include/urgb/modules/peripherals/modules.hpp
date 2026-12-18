// The five peripheral family modules. Each is capture-ready data plus the
// shared safety chain -- none of them contains a guessed packet, and every
// one ships with empty templates and a closed promotion gate.
#pragma once

#include <memory>
#include <vector>

#include "urgb/modules/peripherals/module.hpp"

namespace nrgb::peripherals {

// Glorious Model O (Sinowealth family) -- the owner's own mouse.
// RGB ONLY. This class intentionally has no sensitivity/DPI member, method,
// or field of any kind: there is no code path here that could touch DPI.
// Profile/EEPROM persistence risk is assumed, so the first write is behind
// backup + owner-present + the full promotion gate.
class GloriousModelO final : public PeripheralModule {
public:
    GloriousModelO();
    explicit GloriousModelO(ModuleConfig config) : PeripheralModule(std::move(config)) {}
    static ModuleConfig defaultConfig();
};

class LogitechModule final : public PeripheralModule {
public:
    LogitechModule();
    explicit LogitechModule(ModuleConfig config) : PeripheralModule(std::move(config)) {}
    static ModuleConfig defaultConfig();
};

class SteelSeriesModule final : public PeripheralModule {
public:
    SteelSeriesModule();
    explicit SteelSeriesModule(ModuleConfig config) : PeripheralModule(std::move(config)) {}
    static ModuleConfig defaultConfig();
};

class HyperXModule final : public PeripheralModule {
public:
    HyperXModule();
    explicit HyperXModule(ModuleConfig config) : PeripheralModule(std::move(config)) {}
    static ModuleConfig defaultConfig();
};

class RedragonModule final : public PeripheralModule {
public:
    RedragonModule();
    explicit RedragonModule(ModuleConfig config) : PeripheralModule(std::move(config)) {}
    static ModuleConfig defaultConfig();
};

// All modules, in a stable order. Every one is gate-closed on return.
std::vector<std::unique_ptr<PeripheralModule>> makeAllModules();

}  // namespace nrgb::peripherals
