#include "urgb/security.hpp"
#include <algorithm>
#include <array>
#include <cctype>

namespace urgb {
namespace {

// ---- SHA-256 (FIPS 180-4) -------------------------------------------
constexpr uint32_t kRound[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,
    0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
    0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,
    0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,
    0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
    0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,
    0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,
    0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
    0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

// ---- path normalisation ----------------------------------------------
std::string lowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

// Splits an absolute path into normalised segments. Returns false for
// relative paths, drive-relative paths ("C:file"), UNC paths and any
// ".." that would escape above the root. Case is folded: Windows
// paths are case-insensitive, and the policy must not be bypassed by
// case tricks on either platform.
bool normalizeAbsolute(const std::string& raw, std::string& root,
                       std::vector<std::string>& segments) {
    if (raw.empty() || raw.size() > 1024) return false;
    std::string p = raw;
    std::replace(p.begin(), p.end(), '\\', '/');
    if (p.rfind("//", 0) == 0) return false;  // UNC / network path
    size_t pos = 0;
    if (p.size() >= 3 && std::isalpha((unsigned char)p[0]) && p[1] == ':' &&
        p[2] == '/') {
        root = lowerAscii(p.substr(0, 2));  // "c:"
        pos = 3;
    } else if (p[0] == '/') {
        root = "/";
        pos = 1;
    } else {
        return false;  // relative or drive-relative
    }
    segments.clear();
    while (pos <= p.size()) {
        size_t slash = p.find('/', pos);
        std::string seg = p.substr(
            pos, slash == std::string::npos ? std::string::npos
                                            : slash - pos);
        if (seg == "..") {
            if (segments.empty()) return false;  // escapes the root
            segments.pop_back();
        } else if (!seg.empty() && seg != ".") {
            if (seg.find(':') != std::string::npos) return false;  // ADS
            segments.push_back(lowerAscii(seg));
        }
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }
    return true;
}

bool endsWithDll(const std::string& path) {
    std::string p = lowerAscii(path);
    return p.size() > 4 && p.substr(p.size() - 4) == ".dll";
}

SecurityVerdict refuse(const char* why) { return {false, why}; }

} // namespace

std::string sha256Hex(const uint8_t* data, size_t size) {
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                     0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    std::vector<uint8_t> msg;
    if (size) msg.assign(data, data + size);
    const uint64_t bitLen = (uint64_t)size * 8;
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0);
    for (int i = 7; i >= 0; --i) msg.push_back((uint8_t)(bitLen >> (i * 8)));
    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = ((uint32_t)msg[off + i * 4] << 24) |
                   ((uint32_t)msg[off + i * 4 + 1] << 16) |
                   ((uint32_t)msg[off + i * 4 + 2] << 8) |
                   (uint32_t)msg[off + i * 4 + 3];
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i-15],7) ^ rotr(w[i-15],18) ^ (w[i-15] >> 3);
            uint32_t s1 = rotr(w[i-2],17) ^ rotr(w[i-2],19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t s1 = rotr(e,6) ^ rotr(e,11) ^ rotr(e,25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + s1 + ch + kRound[i] + w[i];
            uint32_t s0 = rotr(a,2) ^ rotr(a,13) ^ rotr(a,22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = s0 + maj;
            hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
    }
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (uint32_t v : h)
        for (int i = 7; i >= 0; --i) out.push_back(hex[(v >> (i * 4)) & 0xF]);
    return out;
}

std::string sha256Hex(const std::string& text) {
    return sha256Hex((const uint8_t*)text.data(), text.size());
}

bool isValidSha256Hex(const std::string& hex) {
    if (hex.size() != 64) return false;
    for (char c : hex)
        if (!std::isxdigit((unsigned char)c)) return false;
    return true;
}

bool constantTimeEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned diff = 0;
    for (size_t i = 0; i < a.size(); ++i)
        diff |= (unsigned)((unsigned char)a[i] ^ (unsigned char)b[i]);
    return diff == 0;
}

bool isPathWithinDirectory(const std::string& path,
                           const std::string& directory) {
    std::string pathRoot, dirRoot;
    std::vector<std::string> pathSegs, dirSegs;
    if (!normalizeAbsolute(path, pathRoot, pathSegs)) return false;
    if (!normalizeAbsolute(directory, dirRoot, dirSegs)) return false;
    if (pathRoot != dirRoot) return false;
    if (pathSegs.size() <= dirSegs.size()) return false;
    return std::equal(dirSegs.begin(), dirSegs.end(), pathSegs.begin());
}

bool isSafeFileName(const std::string& name, std::string& error) {
    auto bad = [&](const char* why) { error = why; return false; };
    if (name.empty() || name.size() > 128) return bad("file name length");
    if (name == "." || name == "..") return bad("traversal name");
    if (name.back() == '.' || name.back() == ' ')
        return bad("trailing dot/space");
    for (char c : name) {
        unsigned char u = (unsigned char)c;
        if (u < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
            return bad("illegal character in file name");
    }
    std::string stem = lowerAscii(name.substr(0, name.find('.')));
    static const char* reserved[] = {"con","prn","aux","nul","com1","com2",
        "com3","com4","com5","com6","com7","com8","com9","lpt1","lpt2",
        "lpt3","lpt4","lpt5","lpt6","lpt7","lpt8","lpt9"};
    for (const char* r : reserved)
        if (stem == r) return bad("reserved device name");
    error.clear();
    return true;
}

SecurityVerdict evaluateLibraryLoad(const LibraryLoadRequest& req) {
    if (!endsWithDll(req.path))
        return refuse("Refused: only .dll libraries may be loaded.");
    const bool inInstall =
        !req.installDir.empty() &&
        isPathWithinDirectory(req.path, req.installDir);
    const bool inSystem =
        !req.systemDir.empty() &&
        isPathWithinDirectory(req.path, req.systemDir);
    if (!inInstall && !inSystem)
        return refuse(
            "Refused: library is outside the install directory and "
            "System32 (relative names, the working directory, temp "
            "and download folders are never trusted).");
    const bool hashPinned = isValidSha256Hex(req.expectedSha256) &&
                            isValidSha256Hex(req.actualSha256) &&
                            constantTimeEqual(lowerAscii(req.expectedSha256),
                                              lowerAscii(req.actualSha256));
    if (!req.signatureVerified && !hashPinned)
        return refuse(
            "Refused: library signature is not verified and no "
            "matching pinned SHA-256 was provided.");
    return {true, "Library load allowed by policy."};
}

SecurityVerdict evaluatePluginLoad(const LibraryLoadRequest& req) {
    if (!endsWithDll(req.path))
        return refuse("Refused: only .dll plugins may be loaded.");
    if (req.installDir.empty() ||
        !isPathWithinDirectory(req.path, req.installDir))
        return refuse(
            "Refused: plugins load only from the install directory.");
    const bool hashPinned = isValidSha256Hex(req.expectedSha256) &&
                            isValidSha256Hex(req.actualSha256) &&
                            constantTimeEqual(lowerAscii(req.expectedSha256),
                                              lowerAscii(req.actualSha256));
    if (!req.signatureVerified || !hashPinned)
        return refuse(
            "Refused: plugin needs a verified signature AND a "
            "matching pinned SHA-256.");
    return {true, "Plugin load allowed by policy."};
}

SecurityVerdict evaluateUpdatePackage(const UpdatePackage& pkg) {
    if (!pkg.userInitiated)
        return refuse(
            "Refused: updates are never downloaded or applied "
            "silently; N/RGB is fully offline.");
    if (pkg.sourceUrl.rfind("https://", 0) != 0)
        return refuse("Refused: update source is not HTTPS.");
    if (!pkg.signatureVerified)
        return refuse("Refused: unsigned remote code is never run.");
    if (!isValidSha256Hex(pkg.expectedSha256) ||
        !isValidSha256Hex(pkg.actualSha256) ||
        !constantTimeEqual(lowerAscii(pkg.expectedSha256),
                           lowerAscii(pkg.actualSha256)))
        return refuse("Refused: update SHA-256 does not match.");
    return {true, "Update package allowed by policy."};
}

bool validateBoundedText(const std::string& text, size_t maxBytes,
                         std::string& error) {
    if (text.size() > maxBytes) {
        error = "text exceeds the allowed length";
        return false;
    }
    for (char c : text) {
        unsigned char u = (unsigned char)c;
        if (u < 0x20 && c != '\t') {
            error = "control character in text";
            return false;
        }
    }
    error.clear();
    return true;
}

} // namespace urgb
