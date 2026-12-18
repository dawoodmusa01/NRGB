#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace urgb {

// Phase 3 — security policy for code loading, updates and inputs.
//
// N/RGB is fully offline and ships as one standalone EXE: it has no
// plugin system and no auto-update mechanism, and this module keeps
// it that way by policy rather than by accident:
//   * The only runtime DLL load in the app is a Windows system DLL,
//     loaded with LOAD_LIBRARY_SEARCH_SYSTEM32 (see win32_main.cpp) so
//     a DLL planted beside the EXE or in the working directory can
//     never be picked up (DLL sideloading / search-order hijack).
//   * evaluateLibraryLoad / evaluatePluginLoad encode that rule for
//     any future code: absolute path, inside the install directory or
//     System32 only, .dll extension, signature or pinned hash
//     verified. Relative names, UNC paths, the current directory and
//     temp/download folders are refused.
//   * There is no update downloader. evaluateUpdatePackage is the
//     gate any future updater must pass: HTTPS origin, valid
//     signature AND matching SHA-256. Unsigned remote code is
//     refused, always.
//   * Path helpers refuse traversal ("..", absolute escapes, drive
//     relative "C:file", NTFS alternate data streams "file:stream",
//     reserved device names) for profile/settings file handling.
struct SecurityVerdict {
    bool allowed = false;
    std::string reason;  // plain-English, shown/logged as-is
};

// SHA-256 (FIPS 180-4), implemented here so hash pinning needs no
// third-party crypto. Returns lowercase hex.
std::string sha256Hex(const uint8_t* data, size_t size);
std::string sha256Hex(const std::string& text);
bool isValidSha256Hex(const std::string& hex);
// Constant-time equality for hash/signature comparisons.
bool constantTimeEqual(const std::string& a, const std::string& b);

// True when `path` (after normalising separators and "." / ".."
// segments textually) stays inside `directory`. Both must be absolute
// Windows-style or POSIX-style paths; mixed/relative input refuses.
bool isPathWithinDirectory(const std::string& path,
                           const std::string& directory);
// A safe relative file name for app-owned files: no separators, no
// traversal, no ADS colon, no reserved names (CON, PRN, AUX, NUL,
// COM1..9, LPT1..9), no trailing dot/space, bounded length.
bool isSafeFileName(const std::string& name, std::string& error);

struct LibraryLoadRequest {
    std::string path;            // must be absolute
    std::string installDir;      // app install directory (absolute)
    std::string systemDir;       // Windows System32 (absolute)
    bool signatureVerified = false;  // Authenticode checked by caller
    std::string expectedSha256;      // pinned hash, "" if none
    std::string actualSha256;        // hash of the file on disk
};
SecurityVerdict evaluateLibraryLoad(const LibraryLoadRequest& req);
// Plugins are stricter: install-dir only (never System32, never a
// user-writable download/temp folder) and signature AND hash pinned.
SecurityVerdict evaluatePluginLoad(const LibraryLoadRequest& req);

struct UpdatePackage {
    std::string sourceUrl;       // must be https://
    bool signatureVerified = false;
    std::string expectedSha256;
    std::string actualSha256;
    bool userInitiated = false;  // silent background update: refused
};
SecurityVerdict evaluateUpdatePackage(const UpdatePackage& pkg);

// Bounded, control-character-free text for names/labels coming from
// files or devices. Rejects NUL/control chars and overlong input.
bool validateBoundedText(const std::string& text, size_t maxBytes,
                         std::string& error);

} // namespace urgb
