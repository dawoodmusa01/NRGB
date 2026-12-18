#include "urgb/modules/peripherals/types.hpp"

namespace nrgb::peripherals {

const char* toString(ModeKind mode) {
    switch (mode) {
        case ModeKind::Off: return "off";
        case ModeKind::Static: return "static";
        case ModeKind::Breathing: return "breathing";
        case ModeKind::SpectrumCycle: return "spectrum-cycle";
        case ModeKind::Wave: return "wave";
    }
    return "unknown";
}

const char* toString(ChannelOrder order) {
    switch (order) {
        case ChannelOrder::Rgb: return "rgb";
        case ChannelOrder::Grb: return "grb";
        case ChannelOrder::Bgr: return "bgr";
        case ChannelOrder::Rbg: return "rbg";
    }
    return "unknown";
}

}  // namespace nrgb::peripherals
