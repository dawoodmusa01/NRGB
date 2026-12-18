#pragma once
#include "urgb/types.hpp"

#include <filesystem>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Backend profiles for the Electron protocol (profile-save / list /
// load / apply / delete). One JSON file, nrgb-profiles.json, in the
// data directory the backend chooses (NRGB_DATA_DIR env var when
// set, otherwise beside the executable).
//
// Rules:
//  - A profile is data only. Saving/loading never touches hardware;
//    applying goes through the same safety gate as a normal apply
//    (the backend owns that part).
//  - Writes are atomic (temp file + rename via atomicWriteFile).
//  - A corrupt or malformed file is a clear error, never a fake
//    empty success, and a failed save changes nothing on disk.
//  - Names are 1..40 characters with no path separators or "..":
//    a name can never escape the data directory (it is a key inside
//    the JSON file, not a file name, and is validated anyway).
//  - Effect must be a known motherboard lighting effect or a software gradient
//    effect ("custom", "custom-rainbow", "multi-colour"); gradient
//    profiles carry their 2..8 stops in `colors`. Saturation and
//    illumination round-trip with identity defaults (100/50) so
//    profiles saved before v1.1.0 load unchanged.
// ---------------------------------------------------------------------------

namespace urgb {

struct BackendProfile {
    std::string name;
    std::vector<std::string> channels;  // "onboard", "argb1", ...
    std::string effect = "static";      // motherboard lighting effect name or "custom"
    RgbColor color{255, 255, 255};
    std::vector<RgbColor> colors;       // custom stops (2..8) or empty
    int brightness = 100;               // 0..100
    int speed = 50;                     // 0..100
    int saturation = 100;               // 0..100, 100 = unchanged
    int illumination = 50;              // 0..100, 50 = unchanged
    // Advanced Colour Engine master values (see EffectSettings).
    int hueShift = 0;
    int colourSaturation = 50;
    int colourLightness = 50;
    int gamma = 100;
    int redGain = 100;
    int greenGain = 100;
    int blueGain = 100;
};

// Validate a profile name on its own (1..40 chars, no path
// traversal, no control characters). Error text is English, ready
// for the protocol.
bool validateBackendProfileName(const std::string& name,
                                std::string& error);
// Full profile validation: name, channels, effect, stops, ranges.
bool validateBackendProfile(const BackendProfile& profile,
                            std::string& error);

class BackendProfileStore {
public:
    explicit BackendProfileStore(std::filesystem::path directory)
        : directory_(std::move(directory)) {}

    std::filesystem::path filePath() const {
        return directory_ / "nrgb-profiles.json";
    }

    // All profiles, sorted by name. A missing file is an honest
    // empty list; a corrupt file is an error (ok=false).
    bool list(std::vector<BackendProfile>& out, std::string& error) const;
    // One profile by exact name; missing name is an error.
    bool load(const std::string& name, BackendProfile& out,
              std::string& error) const;
    // Create or replace the profile with the same name (atomic).
    bool save(const BackendProfile& profile, std::string& error);
    // Delete by exact name; missing name is an error, not success.
    bool remove(const std::string& name, std::string& error);

private:
    bool readAll(std::vector<BackendProfile>& out,
                 std::string& error) const;
    bool writeAll(const std::vector<BackendProfile>& profiles,
                  std::string& error);
    std::filesystem::path directory_;
};

}  // namespace urgb
