// libFuzzer target: malformed SDK frames must never crash the codec.
// Build: cmake -DNRGB_BUILD_FUZZERS=ON with Clang. Run tools/run-fuzz.sh.
#include "urgb/sdk_bridge.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 1024 * 1024) return 0;  // frames are capped at 8 MiB
    std::vector<uint8_t> bytes(data, data + size);
    urgb::sdk::RawFrame frame;
    std::string error;
    if (urgb::sdk::FrameCodec::decode(bytes, frame, error)) {
        // Re-encode what decoded; encoder must survive it too.
        urgb::sdk::FrameCodec::encode(
            frame.header.controllerId,
            static_cast<urgb::sdk::CommandId>(frame.header.commandId),
            frame.payload);
    }
    return 0;
}
