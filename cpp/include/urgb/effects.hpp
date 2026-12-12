#pragma once
#include "urgb/types.hpp"
#include <string>
#include <vector>

namespace urgb {

// Spec Stage 4 effect catalogue. A device only exposes the effects its
// verified record lists; settings are clamped/validated before any write.
const std::vector<std::string>& effectCatalogue();
bool validateSettings(const DeviceRecord& device, EffectSettings& settings, std::string& error);
bool parseHexColor(const std::string& hex, RgbColor& out);

} // namespace urgb
