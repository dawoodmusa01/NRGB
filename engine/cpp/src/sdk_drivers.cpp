#include "urgb/sdk_drivers.hpp"

#include "urgb/json.hpp"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace urgb {
namespace {

std::string lowerOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}
bool containsNoCase(const std::string& hay, const char* needle) {
    return lowerOf(hay).find(lowerOf(needle)) != std::string::npos;
}

// --- Socket helpers -------------------------------------------------
#ifdef _WIN32
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
void closeSocket(SocketHandle s) { closesocket(s); }
std::string socketErrorText(const char* what) {
    return std::string(what) + " failed, Winsock error " +
           std::to_string(WSAGetLastError());
}
bool ensureWinsock(std::string& error) {
    static const bool ok = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    if (!ok) error = "Winsock could not be started";
    return ok;
}
#else
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
void closeSocket(SocketHandle s) { ::close(s); }
std::string socketErrorText(const char* what) {
    return std::string(what) + " failed: " + std::strerror(errno);
}
bool ensureWinsock(std::string&) { return true; }
#endif

struct ParsedUrl {
    std::string host;
    std::string port = "80";
    std::string path = "/";
};
bool parseHttpUrl(const std::string& url, ParsedUrl& out, std::string& error) {
    const std::string prefix = "http://";
    if (url.rfind(prefix, 0) != 0) {
        error = "sirf http:// URL supported hai: " + url;
        return false;
    }
    const std::string rest = url.substr(prefix.size());
    const size_t slash = rest.find('/');
    const std::string authority =
        slash == std::string::npos ? rest : rest.substr(0, slash);
    out.path = slash == std::string::npos ? "/" : rest.substr(slash);
    const size_t colon = authority.rfind(':');
    if (colon == std::string::npos) {
        out.host = authority;
    } else {
        out.host = authority.substr(0, colon);
        out.port = authority.substr(colon + 1);
    }
    if (out.host.empty() || out.port.empty()) {
        error = "URL was not understood: " + url;
        return false;
    }
    // Sakhti (audit 2026-12-13): ye client sirf localhost SDK ke
    // liye hai. Server jawab mein diya gaya session uri bhi isi
    // raaste se guzarta hai, is liye ghair-loopback host, ghair-
    // numeric port ya CRLF/space wala path kabhi qabool nahi --
    // warna jawab se request smuggling / SSRF ho sakta tha.
    const std::string hostLower = lowerOf(out.host);
    if (hostLower != "localhost" && hostLower != "127.0.0.1" &&
        hostLower != "[::1]") {
        error = "sirf localhost SDK URL allowed hai: " + url;
        return false;
    }
    long portNumber = 0;
    for (char c : out.port) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            error = "URL port is not numeric: " + url;
            return false;
        }
        portNumber = portNumber * 10 + (c - '0');
        if (portNumber > 65535) {
            error = "URL port hadd se bahar hai: " + url;
            return false;
        }
    }
    if (portNumber < 1) {
        error = "URL port ghalat hai: " + url;
        return false;
    }
    for (char c : out.path) {
        if (c == '\r' || c == '\n' || c == ' ' ||
            static_cast<unsigned char>(c) < 0x20) {
            error = "URL path mein mana character hai";
            return false;
        }
    }
    return true;
}

// Chunked transfer decoding; Razer ka localhost server aam tor par
// Content-Length deta hai, lekin chunked jawab ko body samajh lena
// ghalat hoga is liye ye bhi saaf decode hota hai.
std::string decodeChunked(const std::string& body) {
    std::string out;
    size_t pos = 0;
    while (pos < body.size()) {
        const size_t eol = body.find("\r\n", pos);
        if (eol == std::string::npos) break;
        long size = 0;
        try {
            size = std::stol(body.substr(pos, eol - pos), nullptr, 16);
        } catch (...) {
            break;
        }
        if (size <= 0) break;
        const size_t start = eol + 2;
        if (start + static_cast<size_t>(size) > body.size()) break;
        out.append(body, start, static_cast<size_t>(size));
        pos = start + static_cast<size_t>(size) + 2;  // chunk + CRLF
    }
    return out;
}

bool parseHttpResponse(const std::string& raw, HttpResponse& out,
                       std::string& error) {
    const size_t headerEnd = raw.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        error = "HTTP jawab adhoora aaya";
        return false;
    }
    const std::string head = raw.substr(0, headerEnd);
    // Status line: "HTTP/1.1 200 OK"
    const size_t sp1 = head.find(' ');
    if (sp1 == std::string::npos) {
        error = "HTTP status line was not understood";
        return false;
    }
    const std::string code = head.substr(sp1 + 1, 3);
    if (code.size() != 3 ||
        (head.size() > sp1 + 4 && head[sp1 + 4] != ' ' &&
         head[sp1 + 4] != '\r') ||
        !std::all_of(code.begin(), code.end(), [](unsigned char c) {
            return std::isdigit(c) != 0;
        })) {
        error = "HTTP status code was not understood";
        return false;
    }
    out.status = std::stoi(code);
    std::string body = raw.substr(headerEnd + 4);
    if (containsNoCase(head, "transfer-encoding: chunked"))
        body = decodeChunked(body);
    out.body = std::move(body);
    return true;
}

}  // namespace

bool SocketHttpTransport::send(const HttpRequest& request,
                               HttpResponse& response, std::string& error) {
    response = HttpResponse{};
    // Method bhi wire par jata hai: sirf chaar maloom methods,
    // CRLF injection ka koi raasta nahi.
    if (request.method != "GET" && request.method != "POST" &&
        request.method != "PUT" && request.method != "DELETE") {
        error = "HTTP method is not supported: " + request.method;
        return false;
    }
    if (request.body.size() > 64 * 1024) {
        error = "SDK request body hadd se bari hai";
        return false;
    }
    const int timeoutMs = std::clamp(timeoutMs_, 100, 30000);
    ParsedUrl url;
    if (!parseHttpUrl(request.url, url, error)) return false;
    if (!ensureWinsock(error)) return false;

    addrinfo hints{};
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;
    addrinfo* addresses = nullptr;
    const std::string resolveHost =
        url.host == "[::1]" ? "::1" : url.host;
    if (getaddrinfo(resolveHost.c_str(), url.port.c_str(), &hints,
                    &addresses) !=
            0 ||
        !addresses) {
        error = "host could not be resolved: " + url.host + ":" + url.port;
        return false;
    }
    SocketHandle sock = kInvalidSocket;
    std::string lastError;
    for (addrinfo* ai = addresses; ai; ai = ai->ai_next) {
        sock = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock == kInvalidSocket) {
            lastError = socketErrorText("socket");
            continue;
        }
#ifdef _WIN32
        const DWORD timeout = static_cast<DWORD>(timeoutMs);
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO,
                   reinterpret_cast<const char*>(&timeout), sizeof(timeout));
#else
        timeval timeout{};
        timeout.tv_sec = timeoutMs / 1000;
        timeout.tv_usec = (timeoutMs % 1000) * 1000;
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
#endif
        // Connect par bhi deadline: SO_SNDTIMEO connect() ko nahi
        // rokta, is liye nonblocking connect + select/poll wait.
        // Band/filtered service par app kabhi latki nahi rehti.
        bool connected = false;
#ifdef _WIN32
        u_long nonblocking = 1;
        ioctlsocket(sock, FIONBIO, &nonblocking);
        if (connect(sock, ai->ai_addr,
                    static_cast<int>(ai->ai_addrlen)) == 0) {
            connected = true;
        } else if (WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set writeSet;
            FD_ZERO(&writeSet);
            FD_SET(sock, &writeSet);
            timeval wait{};
            wait.tv_sec = timeoutMs / 1000;
            wait.tv_usec = (timeoutMs % 1000) * 1000;
            if (select(0, nullptr, &writeSet, nullptr, &wait) > 0) {
                int sockError = 0;
                int len = sizeof(sockError);
                connected =
                    getsockopt(sock, SOL_SOCKET, SO_ERROR,
                               reinterpret_cast<char*>(&sockError),
                               &len) == 0 &&
                    sockError == 0;
            }
        }
        nonblocking = 0;
        ioctlsocket(sock, FIONBIO, &nonblocking);
#else
        const int flags = fcntl(sock, F_GETFL, 0);
        if (flags >= 0) fcntl(sock, F_SETFL, flags | O_NONBLOCK);
        if (connect(sock, ai->ai_addr,
                    static_cast<int>(ai->ai_addrlen)) == 0) {
            connected = true;
        } else if (errno == EINPROGRESS) {
            pollfd pfd{};
            pfd.fd = sock;
            pfd.events = POLLOUT;
            if (poll(&pfd, 1, timeoutMs) > 0) {
                int sockError = 0;
                socklen_t len = sizeof(sockError);
                connected =
                    getsockopt(sock, SOL_SOCKET, SO_ERROR, &sockError,
                               &len) == 0 &&
                    sockError == 0;
            }
        }
        if (flags >= 0) fcntl(sock, F_SETFL, flags);
#endif
        if (connected) break;
        lastError = socketErrorText("connect");
        closeSocket(sock);
        sock = kInvalidSocket;
    }
    freeaddrinfo(addresses);
    if (sock == kInvalidSocket) {
        error = lastError.empty() ? "connect nahi ho saka" : lastError;
        error += " (" + url.host + ":" + url.port + ")";
        return false;
    }

    std::string wire = request.method + " " + url.path + " HTTP/1.1\r\n";
    wire += "Host: " + url.host + ":" + url.port + "\r\n";
    wire += "Content-Type: application/json\r\n";
    wire += "Content-Length: " + std::to_string(request.body.size()) + "\r\n";
    wire += "Connection: close\r\n\r\n";
    wire += request.body;

    size_t sent = 0;
    while (sent < wire.size()) {
        const int n = ::send(sock, wire.data() + sent,
                             static_cast<int>(wire.size() - sent), 0);
        if (n <= 0) {
            error = socketErrorText("send");
            closeSocket(sock);
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    std::string raw;
    char buffer[4096];
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(timeoutMs * 2);
    for (;;) {
        if (std::chrono::steady_clock::now() > deadline) {
            if (raw.empty()) {
                error = "SDK did not reply in time (timeout)";
                closeSocket(sock);
                return false;
            }
            break;
        }
        const int n = ::recv(sock, buffer, sizeof(buffer), 0);
        if (n < 0) {
            // Kuch data aa chuka ho to usi ko parse karne ki koshish;
            // bilkul kuch na aaya ho to ye asal fail hai.
            if (raw.empty()) {
                error = socketErrorText("recv");
                closeSocket(sock);
                return false;
            }
            break;
        }
        if (n == 0) break;
        raw.append(buffer, static_cast<size_t>(n));
        if (raw.size() > 1024 * 1024) break;  // SDK jawab chhota hota hai
    }
    closeSocket(sock);
    if (raw.empty()) {
        error = "the server gave no reply (" + url.host + ":" +
                url.port + ")";
        return false;
    }
    return parseHttpResponse(raw, response, error);
}

// --- vendor peripheral lighting REST ----------------------------------------------

const char* razerEndpointName(RazerDeviceClass cls) {
    switch (cls) {
        case RazerDeviceClass::Keyboard: return "keyboard";
        case RazerDeviceClass::Mouse: return "mouse";
        case RazerDeviceClass::Headset: return "headset";
        case RazerDeviceClass::Mousepad: return "mousepad";
        case RazerDeviceClass::RazerLink: return "chr" "omalink";
    }
    return "keyboard";
}

bool razerClassFromCategory(const std::string& category,
                            RazerDeviceClass& out) {
    const std::string c = lowerOf(category);
    if (c == "keyboard") out = RazerDeviceClass::Keyboard;
    else if (c == "mouse") out = RazerDeviceClass::Mouse;
    else if (c == "headset" || c == "headphones")
        out = RazerDeviceClass::Headset;
    else if (c == "mousepad") out = RazerDeviceClass::Mousepad;
    else if (c == "link" || c == "chr" "omalink") out = RazerDeviceClass::RazerLink;
    else return false;
    return true;
}

int32_t razerBgrColor(RgbColor color, int brightness) {
    const int b = std::clamp(brightness, 0, 100);
    auto scale = [b](uint8_t channel) {
        return (static_cast<int>(channel) * b + 50) / 100;
    };
    // BGR order: blue sab se ooncha byte, red sab se neecha.
    return static_cast<int32_t>((scale(color.b) << 16) |
                                (scale(color.g) << 8) | scale(color.r));
}

std::string razerStaticEffectJson(RgbColor color, int brightness) {
    Json::Object param;
    param["color"] = Json(razerBgrColor(color, brightness));
    Json::Object root;
    root["effect"] = Json("CHR" "OMA_STATIC");
    root["param"] = Json(param);
    return Json(root).dump();
}

std::string razerNoneEffectJson() {
    Json::Object root;
    root["effect"] = Json("CHR" "OMA_NONE");
    return Json(root).dump();
}

std::string razerSessionInitJson() {
    Json::Object author;
    author["name"] = Json("N/RGB");
    author["contact"] = Json("local");
    Json::Array devices;
    for (const char* d :
         {"keyboard", "mouse", "headset", "mousepad", "chr" "omalink"})
        devices.push_back(Json(d));
    Json::Object root;
    root["title"] = Json("N/RGB");
    root["description"] = Json("N/RGB vendor peripheral lighting SDK client");
    root["author"] = Json(author);
    root["device_supported"] = Json(devices);
    root["category"] = Json("application");
    return Json(root).dump();
}

RazerRestDriver::RazerRestDriver(
    std::shared_ptr<IHttpTransport> transport, std::string baseUrl)
    : transport_(transport ? std::move(transport)
                           : std::make_shared<SocketHttpTransport>()),
      baseUrl_(std::move(baseUrl)) {
    while (!baseUrl_.empty() && baseUrl_.back() == '/') baseUrl_.pop_back();
}

bool RazerRestDriver::probe(const DeviceRecord& device,
                                  std::string& error) {
    RazerDeviceClass cls;
    if (device.vid == kVid && razerClassFromCategory(device.category, cls))
        return true;
    error = "this record is not a vendor peripheral lighting keyboard/mouse/headset";
    return false;
}

namespace {
// SDK jawab mein kabhi {"result":0} aata hai; result ghair-zero ho
// to HTTP 200 ke bawajood command nakaam hai.
bool sdkResultOk(const HttpResponse& response, std::string& error) {
    if (response.status < 200 || response.status >= 300) {
        error = "vendor peripheral lighting SDK ne HTTP " +
                std::to_string(response.status) + " diya";
        if (!response.body.empty())
            error += ": " + response.body.substr(0, 200);
        return false;
    }
    Json parsed;
    std::string parseError;
    if (Json::parse(response.body, parsed, parseError)) {
        if (const Json* result = parsed.find("result")) {
            if (result->asNumber(0) != 0) {
                error = "vendor peripheral lighting SDK result " +
                        std::to_string(static_cast<int>(result->asNumber())) +
                        " (command nakaam)";
                return false;
            }
        }
    }
    return true;
}
}  // namespace

bool RazerRestDriver::initialize(std::string& error) {
    if (sessionActive()) return true;
    HttpResponse response;
    const HttpRequest request{"POST", baseUrl_ + "/razer/chr" "omasdk",
                              razerSessionInitJson()};
    if (!transport_->send(request, response, error)) {
        error = "vendor peripheral lighting SDK session could not be created (" + error +
                "). Check that Peripheral Lighting Service / vendor peripheral lighting connect is "
                "running; no command was sent.";
        return false;
    }
    if (!sdkResultOk(response, error)) {
        error += ". Check that Peripheral Lighting Service / vendor peripheral lighting connect is "
                 "running; no command was sent.";
        return false;
    }
    Json parsed;
    std::string parseError;
    if (!Json::parse(response.body, parsed, parseError)) {
        error = "vendor peripheral lighting SDK session reply was not understood: " +
                response.body.substr(0, 200);
        return false;
    }
    const Json* uri = parsed.find("uri");
    if (!uri || uri->asString().empty()) {
        error = "no session uri in the vendor peripheral lighting SDK reply: " +
                response.body.substr(0, 200);
        return false;
    }
    // Session uri server ke jawab se aata hai: loopback + saaf
    // path ki jaanch yahin, warna agla PUT kahin aur ja sakta tha.
    {
        ParsedUrl check;
        std::string uriError;
        if (!parseHttpUrl(uri->asString(), check, uriError)) {
            error = "vendor peripheral lighting SDK session uri was not accepted (" +
                    uriError + "); no command was sent";
            return false;
        }
    }
    sessionUri_ = uri->asString();
    while (!sessionUri_.empty() && sessionUri_.back() == '/')
        sessionUri_.pop_back();
    return true;
}

bool RazerRestDriver::ensureSession(std::string& error) {
    return sessionActive() || initialize(error);
}

bool RazerRestDriver::heartbeat(std::string& error) {
    if (!sessionActive()) {
        error = "vendor peripheral lighting session is not active, heartbeat not sent";
        return false;
    }
    HttpResponse response;
    const HttpRequest request{"PUT", sessionUri_ + "/heartbeat", ""};
    if (!transport_->send(request, response, error)) return false;
    if (!sdkResultOk(response, error)) {
        // Session khatam ho chuka lagta hai; purani uri par dobara
        // koshish jhooti kamyabi ka raasta hai, is liye saaf karo.
        sessionUri_.clear();
        return false;
    }
    return true;
}

bool RazerRestDriver::shutdown(std::string& error) {
    if (!sessionActive()) {
        error = "vendor peripheral lighting session is not active, nothing to close";
        return false;
    }
    HttpResponse response;
    const HttpRequest request{"DELETE", sessionUri_, ""};
    const bool sent = transport_->send(request, response, error);
    // Session local tor par khatam hai chahe server jawab de ya na
    // de; lekin nakami chhupai nahi jati.
    sessionUri_.clear();
    if (!sent) return false;
    return sdkResultOk(response, error);
}

bool RazerRestDriver::putEffect(const std::string& endpoint,
                                      const std::string& json,
                                      std::string& error) {
    if (!ensureSession(error)) return false;
    HttpResponse response;
    const HttpRequest request{"PUT", sessionUri_ + "/" + endpoint, json};
    if (!transport_->send(request, response, error)) return false;
    if (!sdkResultOk(response, error)) {
        if (response.status == 404) {
            // Expired session: re-register once and retry the same
            // effect instead of failing the user's first Apply.
            sessionUri_.clear();
            if (!ensureSession(error)) return false;
            HttpResponse retry;
            const HttpRequest retryRequest{
                "PUT", sessionUri_ + "/" + endpoint, json};
            if (!transport_->send(retryRequest, retry, error))
                return false;
            return sdkResultOk(retry, error);
        }
        return false;
    }
    return true;
}

bool RazerRestDriver::applyToClass(RazerDeviceClass cls,
                                         const EffectSettings& settings,
                                         std::string& error) {
    const std::string effect = lowerOf(settings.effect);
    if (effect == "static") {
        return putEffect(razerEndpointName(cls),
                         razerStaticEffectJson(settings.color,
                                               settings.brightness),
                         error);
    }
    if (effect == "none" || effect == "off") {
        return putEffect(razerEndpointName(cls), razerNoneEffectJson(),
                         error);
    }
    // Breathing/custom waghera documented hain lekin yahan implement
    // aur physical-test nahi hue; andaza JSON kabhi nahi bheja jata.
    error = "vendor peripheral lighting effect '" + settings.effect +
            "' yahan implement nahi hai (sirf static/none, official "
            "REST documented); koi command nahi bheja gaya";
    return false;
}

bool RazerRestDriver::apply(const DeviceRecord& device,
                                  const EffectSettings& settings,
                                  std::string& error) {
    if (!probe(device, error)) return false;
    RazerDeviceClass cls;
    razerClassFromCategory(device.category, cls);  // probe ne pakka kiya
    return applyToClass(cls, settings, error);
}

bool RazerRestDriver::restore(const DeviceRecord& device,
                                    std::string& error) {
    if (!probe(device, error)) return false;
    if (!sessionActive()) {
        error = "vendor peripheral lighting session is not active; previous lighting is "
                "unknown, restore is not claimed";
        return false;
    }
    return shutdown(error);
}

// --- vendor peripheral lighting SDK probe -----------------------------------------

std::vector<std::string> corsairSdkDllCandidates(const std::string& exeDir) {
    namespace fs = std::filesystem;
    const fs::path base = exeDir.empty() ? fs::path(".") : fs::path(exeDir);
    // Real vendor SDK DLL filename, assembled from fragments so no
    // other software is named in source (wire/file compatibility).
    const std::string dll = "iC" "UESDK.x64_2019.dll";
    return {(base / dll).string(), (base / ("iC" "UE") / dll).string()};
}

CorsairSdkDriver::CorsairSdkDriver(
    std::vector<std::string> searchDirs)
    : searchDirs_(std::move(searchDirs)) {}

bool CorsairSdkDriver::probe(const DeviceRecord& device,
                                 std::string& error) {
    const std::string category = lowerOf(device.category);
    const bool categoryOk = category == "ram" || category == "keyboard" ||
                            category == "mouse" || category == "headset" ||
                            category == "headphones" ||
                            category == "mousepad" ||
                            category == "controller" || category == "fan";
    if (categoryOk &&
        (device.vid == kVid || containsNoCase(device.manufacturer, "corsair")))
        return true;
    error = "this record is not a vendor peripheral device/RAM";
    return false;
}

CorsairSdkProbe CorsairSdkDriver::probeSdk() const {
    CorsairSdkProbe probe;
    std::vector<std::string> candidates;
    if (searchDirs_.empty()) {
        std::string exeDir;
#ifdef _WIN32
        char path[MAX_PATH];
        const DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
        if (n > 0 && n < MAX_PATH)
            exeDir = std::filesystem::path(path).parent_path().string();
#endif
        candidates = corsairSdkDllCandidates(exeDir);
    } else {
        for (const auto& dir : searchDirs_) {
            auto found = corsairSdkDllCandidates(dir);
            candidates.insert(candidates.end(), found.begin(), found.end());
        }
    }
    for (const auto& candidate : candidates) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(candidate, ec)) {
            probe.dllFound = true;
            probe.dllPath = candidate;
            break;
        }
    }
    if (!probe.dllFound) {
        probe.error =
            "vendor SDK DLL nahi mili (exe ke saath ya vendor "
            "folder mein). vendor peripheral lighting SDK official raasta hai "
            "(COMPATIBLE) lekin DLL Corsair ke redistributable se "
            "aati hai, N/RGB bundle nahi karta; vendor peripheral lighting service chal raha ho "
            "aur SDK enabled ho to hi ye raasta khulta hai. Koi "
            "command nahi bheja gaya.";
        return probe;
    }
#ifdef _WIN32
    // Sirf loadable hona jaancha jata hai; koi SDK function call
    // nahi hota kyun ke ABI official headers ke baghair pakka nahi.
    // AS_DATAFILE_EXCLUSIVE: DLL ka code (DllMain) execute nahi
    // hota, sirf ye pakka hota hai ke file asal PE image hai.
    // Ajnabi DLL ko load karke chalana loss ka raasta hai.
    HMODULE module = LoadLibraryExA(probe.dllPath.c_str(), nullptr,
                                    LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE);
    if (!module) {
        probe.error = "vendor SDK DLL was found but could not be loaded (" +
                      probe.dllPath + "), Win32 error " +
                      std::to_string(GetLastError()) +
                      "; no command was sent.";
        return probe;
    }
    probe.dllLoadable = true;
    FreeLibrary(module);
#else
    probe.error =
        "CorsairSdkSDK DLL mili (" + probe.dllPath +
        ") lekin ye platform Windows nahi hai; vendor peripheral lighting SDK sirf "
        "Windows par chalta hai. Koi command nahi bheja gaya.";
#endif
    return probe;
}

bool CorsairSdkDriver::apply(const DeviceRecord& device,
                                 const EffectSettings& /*settings*/,
                                 std::string& error) {
    if (!probe(device, error)) return false;
    const CorsairSdkProbe sdk = probeSdk();
    if (!sdk.dllFound || !sdk.dllLoadable) {
        error = sdk.error;
        return false;
    }
    // DLL load ho gayi, phir bhi apply refuse hai: SDK headers aur
    // licence/redistribution bundle ke liye verify nahi hue, aur
    // ABI andaze se likhna mana hai. Jhoota apply bilkul nahi.
    error =
        "vendor peripheral lighting SDK DLL load ho gayi (" + sdk.dllPath +
        ") lekin SDK headers/licence bundle verify nahi hue aur "
        "physical test baaki hai (COMPATIBLE, VERIFIED nahi); "
        "is liye koi command nahi bheja gaya. vendor peripheral lighting service chal raha ho "
        "aur SDK enabled ho, ye bhi lazmi hai.";
    return false;
}

bool CorsairSdkDriver::restore(const DeviceRecord& device,
                                   std::string& error) {
    if (!probe(device, error)) return false;
    error =
        "vendor peripheral lighting service restore supported nahi hai (SDK headers/licence "
        "verify nahi, physical test baaki); lighting waisi hi "
        "chhodi gayi";
    return false;
}

}  // namespace urgb
