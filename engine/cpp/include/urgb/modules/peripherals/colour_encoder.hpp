// Original colour encoder: brightness scaling + channel-order packing.
// Pure local math, no device knowledge.
#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "urgb/modules/peripherals/types.hpp"

namespace nrgb::peripherals {

// Scale one channel by a brightness percentage (0..100), rounded to nearest.
// Returns false (and leaves `out` untouched) if percent > 100.
bool scaleChannel(std::uint8_t value, std::uint8_t brightnessPercent, std::uint8_t& out);

// Encode one colour at a brightness into three packed bytes in `order`.
// Returns false with `error` set on invalid input; never silently clamps.
bool encodeColour(Colour colour, std::uint8_t brightnessPercent, ChannelOrder order,
                  std::array<std::uint8_t, 3>& out, std::string& error);

// Encode exactly `expectedZones` colours, concatenated zone by zone.
// Rejects a zone-count mismatch instead of padding or truncating.
bool encodeZones(const std::vector<Colour>& zoneColours, std::size_t expectedZones,
                 std::uint8_t brightnessPercent, ChannelOrder order,
                 std::vector<std::uint8_t>& out, std::string& error);

}  // namespace nrgb::peripherals
