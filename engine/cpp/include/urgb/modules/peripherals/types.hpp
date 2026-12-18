// N/RGB peripherals staging -- original clean-room code.
// No third-party protocol bytes, packet layouts, or register values appear
// anywhere in this tree. Write templates ship empty and stay behind the
// promotion gate until validated from our own captures.
#pragma once

#include <cstdint>

namespace nrgb::peripherals {

struct Colour {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

inline bool operator==(const Colour& a, const Colour& b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

// Byte order a zone's three channels are packed in. Which order a given
// device actually uses is a capture question, not an assumption: modules
// declare it as pending until a capture proves it.
enum class ChannelOrder { Rgb, Grb, Bgr, Rbg };

enum class ModeKind { Off, Static, Breathing, SpectrumCycle, Wave };

enum class Direction { None, LeftToRight, RightToLeft, Clockwise, CounterClockwise };

const char* toString(ModeKind mode);
const char* toString(ChannelOrder order);

}  // namespace nrgb::peripherals
