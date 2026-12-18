#pragma once
#include "urgb/driver.hpp"
#include "urgb/types.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace urgb {

// ------------------------------------------------------------------
// Official-SDK drivers (2026-12-13).
//
// Clean-room usool: sirf official SDK / documented protocol istemal
// hota hai, kisi aur project ka code ya protocol copy nahi. Status
// har driver ka COMPATIBLE hai (physical test baaki); VERIFIED sirf
// ASUS 0B05:19AF hai. Jo cheez pakki maloom nahi (matrix size, zone
// count, ABI struct) woh andaze se nahi likhi jati -- wahan driver
// saaf error deta hai, fake success kabhi nahi.
// ------------------------------------------------------------------

// --- Injectable HTTP transport -------------------------------------
// Asal transport SocketHttpTransport hai (Windows Winsock / POSIX
// sockets). Tests mock transport dete hain, asal network test mein
// kabhi nahi chalta.
struct HttpRequest {
    std::string method;  // "GET" / "POST" / "PUT" / "DELETE"
    std::string url;     // "http://host:port/path"
    std::string body;    // JSON, khaali ho sakta hai
};
struct HttpResponse {
    int status = 0;      // HTTP status code, 0 = jawab hi nahi aaya
    std::string body;
};
class IHttpTransport {
public:
    virtual ~IHttpTransport() = default;
    // false = transport-level fail (connect/timeout/...), error mein
    // asal wajah. HTTP error status bhi true ke saath wapas aata hai
    // taake caller status dekh kar faisla kare.
    virtual bool send(const HttpRequest& request, HttpResponse& response,
                      std::string& error) = 0;
};

// Minimal HTTP/1.1 client over a plain socket. Sirf http:// (SDK
// localhost par hai, TLS ki zaroorat nahi). Timeout lazmi hai taake
// band service par app latki na rahe.
class SocketHttpTransport : public IHttpTransport {
public:
    explicit SocketHttpTransport(int timeoutMs = 3000)
        : timeoutMs_(timeoutMs) {}
    bool send(const HttpRequest& request, HttpResponse& response,
              std::string& error) override;
private:
    int timeoutMs_;
};

// --- vendor peripheral lighting SDK (official REST API) --------------------------
// Razer ka official vendor peripheral lighting SDK REST server localhost:54235 par
// chalta hai; is ke liye Peripheral Lighting Service / vendor peripheral lighting connect ka chalna
// lazmi hai. Session vendor REST endpoint par POST se banta hai, jawab mein
// session uri milta hai, phir PUT {uri}/keyboard|mouse|headset|
// mousepad|link par effect JSON jata hai, heartbeat se
// session zinda rehta hai, DELETE {uri} session band karta hai.
// Sirf documented static/none effects implement hain:
// custom matrix ke zone counts (keyboard/mouse/headset) yahan
// verified nahi, is liye andaza matrix kabhi nahi bheja jata.
// Rang BGR order mein hai: (blue << 16) | (green << 8) | red.
enum class RazerDeviceClass { Keyboard, Mouse, Headset, Mousepad, RazerLink };
const char* razerEndpointName(RazerDeviceClass cls);  // "keyboard", ...
bool razerClassFromCategory(const std::string& category,
                            RazerDeviceClass& out);

// Brightness 0..100 rang par scale hoti hai (SDK mein alag
// brightness field documented nahi is effect ke liye).
int32_t razerBgrColor(RgbColor color, int brightness);
std::string razerStaticEffectJson(RgbColor color, int brightness);
std::string razerNoneEffectJson();
std::string razerSessionInitJson();

class RazerRestDriver : public IDriver {
public:
    static constexpr uint16_t kVid = 0x1532;
    static constexpr const char* kBaseUrl = "http://localhost:54235";
    static CompatibilityStatus status() {
        return CompatibilityStatus::Compatible;
    }

    // transport nullptr ho to asal SocketHttpTransport banta hai.
    explicit RazerRestDriver(
        std::shared_ptr<IHttpTransport> transport = nullptr,
        std::string baseUrl = kBaseUrl);

    std::string name() const override { return "razer-rest"; }
    // Pehchan: Razer VID + supported category. Session yahan nahi
    // banta (probe ka kaam sirf pehchan hai).
    bool probe(const DeviceRecord& device, std::string& error) override;
    // static / none (off) asal REST call se jata hai. Baaki effects
    // saaf refuse: documented hain lekin yahan implement/verified
    // nahi. Peripheral Lighting Service band ho to session nahi banta aur saaf error
    // wapas aata hai -- fake success kabhi nahi.
    bool apply(const DeviceRecord& device, const EffectSettings& settings,
               std::string& error) override;
    // Pichli lighting maloom nahi, is liye restore ka matlab hai
    // session band karna (DELETE) taake control Peripheral Lighting Service ko wapas
    // mile. Session hi na ho to saaf error.
    bool restore(const DeviceRecord& device, std::string& error) override;

    bool initialize(std::string& error);   // POST session, uri rakhta hai
    bool heartbeat(std::string& error);    // PUT {uri}/heartbeat
    bool shutdown(std::string& error);     // DELETE {uri}
    bool applyToClass(RazerDeviceClass cls, const EffectSettings& settings,
                      std::string& error);
    bool sessionActive() const { return !sessionUri_.empty(); }
    const std::string& sessionUri() const { return sessionUri_; }

private:
    bool ensureSession(std::string& error);
    bool putEffect(const std::string& endpoint, const std::string& json,
                   std::string& error);
    std::shared_ptr<IHttpTransport> transport_;
    std::string baseUrl_;
    std::string sessionUri_;
};

// --- vendor peripheral lighting SDK (official, runtime DLL probe) ----------------
// Official vendor peripheral lighting SDK ke liye vendor peripheral lighting service ka chalna aur SDK ka enabled hona
// lazmi hai; DLL (CorsairSdkSDK.x64_2019.dll) Corsair ke redistributable
// se aati hai aur licence Corsair ki hai -- N/RGB use bundle nahi
// karta jab tak licence/redistribution verify na ho. Yahan sirf
// runtime par DLL dhoondhna aur (Windows par) LoadLibrary se
// loadable hona jaanchna hai. SDK ke ABI structs/function
// signatures official headers ke baghair andaze se nahi likhe
// jate, is liye apply hamesha saaf refuse karta hai wajah ke saath.
// Vengeance RGB Pro (CMW... DDR4, CMH... Pro SL/DDR5) ki pehchan
// ram_backend.cpp mein hai; ye driver usi COMPATIBLE raaste ka
// probe hissa hai, control ka dawa nahi.
std::vector<std::string> corsairSdkDllCandidates(const std::string& exeDir);

struct CorsairSdkProbe {
    bool dllFound = false;
    bool dllLoadable = false;  // sirf Windows LoadLibrary se pakka
    std::string dllPath;
    std::string error;         // na mile / load na ho to asal wajah
    CompatibilityStatus status = CompatibilityStatus::Compatible;
};

class CorsairSdkDriver : public IDriver {
public:
    static constexpr uint16_t kVid = 0x1B1C;
    static CompatibilityStatus status() {
        return CompatibilityStatus::Compatible;
    }

    // searchDirs khaali hon to exe ke saath wali jagah (aur us ke
    // vendor subfolder) dekhi jati hai. Tests apni directory dete hain.
    explicit CorsairSdkDriver(std::vector<std::string> searchDirs = {});

    std::string name() const override { return "corsair-sdk"; }
    // Pehchan: Corsair VID, ya RAM/peripheral record jis ka maker
    // Corsair ho. DLL probe yahan nahi hota.
    bool probe(const DeviceRecord& device, std::string& error) override;
    // Hamesha refuse, wajah ke saath: DLL na mile to woh wajah,
    // mile to SDK headers/licence bundle verify na hone ki wajah.
    bool apply(const DeviceRecord& device, const EffectSettings& settings,
               std::string& error) override;
    bool restore(const DeviceRecord& device, std::string& error) override;

    CorsairSdkProbe probeSdk() const;

private:
    std::vector<std::string> searchDirs_;
};

}  // namespace urgb
