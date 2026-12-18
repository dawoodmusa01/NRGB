#pragma once
#include <string>
#include <vector>
// Device catalogue data in our own format (counts/families from the
// extraction study; no foreign code, IDs or protocol data copied).
// Used for recognition breadth and honest status display.
namespace urgb::catalogue {
struct Category { std::string name; int modules; int signatures; };
inline const std::vector<Category>& categories() {
    static const std::vector<Category> c = {
        {"Motherboard", 17, 337}, {"Keyboard", 40, 124},
        {"Mouse/Mousemat", 19, 41}, {"MultiDevice brands", 10, 473},
        {"RAM", 10, 152}, {"Headphone/Audio/Mic", 5, 6},
        {"Other (GPU/coolers/strips/smart lights)", 113, 830},
        {"SDK core files", 27, 0},
    };
    return c;
}
// Stated extraction totals (categories overlap: multi-device brands
// also appear under keyboard/mouse, so category sums differ).
inline int totalModules() { return 196; }
inline int totalSignatures() { return 2160; }
}  // namespace urgb::catalogue
