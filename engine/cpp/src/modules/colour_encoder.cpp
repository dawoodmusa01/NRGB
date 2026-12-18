#include "urgb/modules/peripherals/colour_encoder.hpp"

namespace nrgb::peripherals {

bool scaleChannel(std::uint8_t value, std::uint8_t brightnessPercent, std::uint8_t& out) {
    if (brightnessPercent > 100) {
        return false;
    }
    const unsigned scaled = (static_cast<unsigned>(value) * brightnessPercent + 50u) / 100u;
    out = static_cast<std::uint8_t>(scaled > 255u ? 255u : scaled);
    return true;
}

bool encodeColour(Colour colour, std::uint8_t brightnessPercent, ChannelOrder order,
                  std::array<std::uint8_t, 3>& out, std::string& error) {
    if (brightnessPercent > 100) {
        error = "brightnessPercent must be 0..100";
        return false;
    }
    std::uint8_t r = 0, g = 0, b = 0;
    scaleChannel(colour.r, brightnessPercent, r);
    scaleChannel(colour.g, brightnessPercent, g);
    scaleChannel(colour.b, brightnessPercent, b);
    switch (order) {
        case ChannelOrder::Rgb: out = {r, g, b}; break;
        case ChannelOrder::Grb: out = {g, r, b}; break;
        case ChannelOrder::Bgr: out = {b, g, r}; break;
        case ChannelOrder::Rbg: out = {r, b, g}; break;
    }
    error.clear();
    return true;
}

bool encodeZones(const std::vector<Colour>& zoneColours, std::size_t expectedZones,
                 std::uint8_t brightnessPercent, ChannelOrder order,
                 std::vector<std::uint8_t>& out, std::string& error) {
    if (expectedZones == 0) {
        error = "expectedZones must be at least 1";
        return false;
    }
    if (zoneColours.size() != expectedZones) {
        error = "zone colour count does not match declared zone count";
        return false;
    }
    std::vector<std::uint8_t> encoded;
    encoded.reserve(expectedZones * 3);
    for (const Colour& c : zoneColours) {
        std::array<std::uint8_t, 3> bytes{};
        if (!encodeColour(c, brightnessPercent, order, bytes, error)) {
            return false;
        }
        encoded.insert(encoded.end(), bytes.begin(), bytes.end());
    }
    out = std::move(encoded);
    error.clear();
    return true;
}

}  // namespace nrgb::peripherals
