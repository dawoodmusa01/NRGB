// libFuzzer target: malformed JSON must never crash the parser.
// Build: cmake -DNRGB_BUILD_FUZZERS=ON with Clang. Run tools/run-fuzz.sh.
#include "urgb/json.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 1024 * 1024) return 0;  // config files are small
    std::string text(reinterpret_cast<const char*>(data), size);
    urgb::Json out;
    std::string error;
    if (urgb::Json::parse(text, out, error)) {
        // Round-trip: serializer must survive anything parser accepted.
        std::string dumped = out.dump(2);
        urgb::Json again;
        std::string error2;
        urgb::Json::parse(dumped, again, error2);
    }
    return 0;
}
