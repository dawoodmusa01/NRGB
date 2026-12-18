// N/RGB official-SDK driver tests (vendor peripheral lighting REST, vendor peripheral lighting service
// probe, HP OMEN skeleton). Transport mock hai: asal network, asal
// Peripheral Lighting Service/vendor peripheral lighting service aur asal hardware yahan kabhi nahi chalta. Physical
// test baaki hai, is liye koi status VERIFIED nahi ho sakta.
#include "urgb/conflict.hpp"
#include "urgb/peripheral_drivers.hpp"
#include "urgb/ram_backend.hpp"
#include "urgb/sdk_drivers.hpp"
#include "urgb/universal_engine.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace urgb;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

namespace {

// Mock HTTP transport: tayyar jawab queue se deta hai, har request
// record karta hai. Queue khaali ho to transport fail (Peripheral Lighting Service band
// wali halat).
struct MockTransport : IHttpTransport {
    std::vector<HttpRequest> requests;
    std::vector<HttpResponse> replies;
    bool failAll = false;
    bool send(const HttpRequest& request, HttpResponse& response,
              std::string& error) override {
        requests.push_back(request);
        if (failAll || replies.empty()) {
            error = "connect failed: Connection refused (mock)";
            return false;
        }
        response = replies.front();
        replies.erase(replies.begin());
        return true;
    }
};

bool contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}
bool hasCategory(const DriverFamilyDescriptor& fam, const char* cat) {
    for (const auto& c : fam.categories)
        if (c == cat) return true;
    return false;
}
DeviceRecord razerRecord(const char* category) {
    DeviceRecord rec;
    rec.id = std::string("razer-") + category;
    rec.manufacturer = "Razer";
    rec.category = category;
    rec.connection = "usb-hid";
    rec.vid = 0x1532;
    rec.pid = 0x9999;
    rec.status = CompatibilityStatus::Compatible;
    return rec;
}

}  // namespace

int main() {
    std::string err;

    // --- JSON builder / BGR order ---
    // BGR: blue<<16 | green<<8 | red. Lal (255,0,0) = 255,
    // neela (0,0,255) = 255<<16, hara (0,255,0) = 255<<8.
    CHECK(razerBgrColor({255, 0, 0}, 100) == 255, "BGR red low byte");
    CHECK(razerBgrColor({0, 255, 0}, 100) == (255 << 8), "BGR green mid");
    CHECK(razerBgrColor({0, 0, 255}, 100) == (255 << 16), "BGR blue high");
    CHECK(razerBgrColor({255, 255, 255}, 50) == ((128 << 16) | (128 << 8) | 128),
          "brightness 50 rang scale karta hai");
    CHECK(razerBgrColor({255, 0, 0}, 0) == 0, "brightness 0 = band rang");
    CHECK(razerBgrColor({255, 0, 0}, 250) == 255, "brightness clamp 100");
    const std::string staticJson = razerStaticEffectJson({255, 0, 0}, 100);
    CHECK(contains(staticJson, "\"CHR" "OMA_STATIC\""), "static effect naam");
    CHECK(contains(staticJson, "\"color\":255"), "static BGR color JSON mein");
    CHECK(contains(razerNoneEffectJson(), "\"CHR" "OMA_NONE\""), "none effect");
    const std::string initJson = razerSessionInitJson();
    CHECK(contains(initJson, "\"device_supported\"") &&
              contains(initJson, "\"headset\""),
          "session init app info + headset supported");

    // --- Mock session / apply / heartbeat / delete ---
    auto mock = std::make_shared<MockTransport>();
    mock->replies = {
        {200, "{\"sessionid\":123,\"uri\":\"http://localhost:54235/razer/"
              "vendor-sdk/abc\"}"},
        {200, "{\"result\":0}"},  // keyboard static
        {200, "{\"result\":0}"},  // headset none
        {200, "{\"result\":0}"},  // heartbeat
        {200, "{\"result\":0}"},  // delete
    };
    RazerRestDriver razer(mock);
    CHECK(RazerRestDriver::status() == CompatibilityStatus::Compatible,
          "Razer status COMPATIBLE, VERIFIED nahi");
    CHECK(razer.probe(razerRecord("keyboard"), err), "Razer keyboard probe");
    CHECK(razer.probe(razerRecord("headset"), err), "Razer headset probe");
    CHECK(!razer.probe(razerRecord("ram"), err), "Razer RAM probe refuse");
    EffectSettings settings;
    settings.effect = "static";
    settings.color = {0, 0, 255};
    settings.brightness = 100;
    CHECK(razer.apply(razerRecord("keyboard"), settings, err),
          "mock static apply kamyab");
    CHECK(razer.sessionActive(), "session uri rakha gaya");
    CHECK(mock->requests.size() == 2, "session POST + effect PUT");
    if (mock->requests.size() == 2) {
        CHECK(mock->requests[0].method == "POST" &&
                  contains(mock->requests[0].url, "/razer/chr" "omasdk"),
              "session POST documented raaste par");
        CHECK(mock->requests[1].method == "PUT" &&
                  mock->requests[1].url ==
                      "http://localhost:54235/razer/vendor-sdk/abc/keyboard",
              "effect PUT session uri/keyboard par");
        CHECK(contains(mock->requests[1].body, "\"color\":16711680"),
              "neela BGR 255<<16 body mein");
    }
    settings.effect = "off";
    CHECK(razer.apply(razerRecord("headset"), settings, err),
          "headset none apply");
    CHECK(mock->requests.size() == 3 &&
              contains(mock->requests[2].url, "/headset") &&
              contains(mock->requests[2].body, "CHR" "OMA_NONE"),
          "headset endpoint + none effect");
    CHECK(razer.heartbeat(err), "heartbeat kamyab");
    CHECK(mock->requests.size() == 4 &&
              mock->requests[3].method == "PUT" &&
              contains(mock->requests[3].url, "/heartbeat"),
          "heartbeat PUT {uri}/heartbeat");
    CHECK(razer.shutdown(err), "shutdown DELETE kamyab");
    CHECK(mock->requests.size() == 5 &&
              mock->requests[4].method == "DELETE" &&
              mock->requests[4].url ==
                  "http://localhost:54235/razer/vendor-sdk/abc",
          "DELETE session uri");
    CHECK(!razer.sessionActive(), "shutdown ke baad session band");

    // Undocumented/unimplemented effect: saaf refuse, request zero.
    auto mock2 = std::make_shared<MockTransport>();
    RazerRestDriver razer2(mock2);
    settings.effect = "breathing";
    CHECK(!razer2.apply(razerRecord("mouse"), settings, err) &&
              contains(err, "static/none"),
          "breathing implement nahi, saaf refuse");
    CHECK(mock2->requests.empty(), "refuse par koi request nahi gaya");

    // --- Peripheral Lighting Service band: session nahi, fake success nahi ---
    auto mock3 = std::make_shared<MockTransport>();
    mock3->failAll = true;
    RazerRestDriver razer3(mock3);
    settings.effect = "static";
    CHECK(!razer3.apply(razerRecord("keyboard"), settings, err),
          "Peripheral Lighting Service band ho to apply fail");
    CHECK(contains(err, "Peripheral Lighting Service"), "error Peripheral Lighting Service ki taraf ishara karta hai");
    CHECK(!razer3.sessionActive(), "band Peripheral Lighting Service par session nahi bana");
    // HTTP error bhi kamyabi nahi banta.
    auto mock4 = std::make_shared<MockTransport>();
    mock4->replies = {{404, "not found"}};
    RazerRestDriver razer4(mock4);
    CHECK(!razer4.initialize(err) && contains(err, "404"),
          "HTTP 404 session fail, wajah ke saath");
    // result != 0 bhi fail hai, HTTP 200 ke bawajood.
    auto mock5 = std::make_shared<MockTransport>();
    mock5->replies = {
        {200, "{\"uri\":\"http://localhost:54235/razer/vendor-sdk/x\"}"},
        {200, "{\"result\":87}"}};
    RazerRestDriver razer5(mock5);
    CHECK(!razer5.apply(razerRecord("mouse"), settings, err) &&
              contains(err, "87"),
          "SDK result ghair-zero = command nakaam");

    // --- vendor peripheral lighting service DLL probe ---
    namespace fs = std::filesystem;
    const fs::path emptyDir =
        fs::temp_directory_path() / "nrgb-sdk-test-empty";
    fs::remove_all(emptyDir);
    fs::create_directories(emptyDir);
    CorsairSdkDriver corsair({emptyDir.string()});
    CHECK(CorsairSdkDriver::status() == CompatibilityStatus::Compatible,
          "Corsair status COMPATIBLE");
    const CorsairSdkProbe missing = corsair.probeSdk();
    CHECK(!missing.dllFound && !missing.dllLoadable,
          "DLL na mile to probe saaf fail");
    CHECK(contains(missing.error, "vendor SDK DLL") &&
              contains(missing.error, "COMPATIBLE"),
          "DLL missing error wajah + status ke saath");
    DeviceRecord ram;
    ram.category = "ram";
    ram.manufacturer = "Corsair";
    ram.status = CompatibilityStatus::Compatible;
    CHECK(corsair.probe(ram, err), "Corsair RAM record probe");
    CHECK(!corsair.apply(ram, settings, err) &&
              contains(err, "vendor SDK DLL"),
          "DLL missing par apply refuse, fake nahi");
    // DLL maujood ho (nakli khaali file) tab bhi apply refuse:
    // Windows par load fail hoga, doosre platform par platform
    // wajah; dono soorat mein command nahi jata.
    {
        std::ofstream dll(emptyDir / ("iC" "UESDK.x64_2019.dll"));
        dll << "not a real dll";
    }
    const CorsairSdkProbe present = corsair.probeSdk();
    CHECK(present.dllFound, "DLL file mili to probe found");
    CHECK(!present.dllLoadable, "nakli DLL loadable nahi mani gayi");
    CHECK(!corsair.apply(ram, settings, err) && !err.empty(),
          "DLL milne par bhi apply refuse (headers/licence verify nahi)");
    fs::remove_all(emptyDir);
    const auto candidates = corsairSdkDllCandidates("C:/NRGB");
    CHECK(candidates.size() == 2 &&
              contains(candidates[0], "iC" "UESDK.x64_2019.dll") &&
              contains(candidates[1], "iC" "UE"),
          "DLL candidates exe ke saath + vendor folder");

    // --- CMW Vengeance RGB Pro classification ---
    auto cmw = classifyRamModule("DIMM 1", "Corsair",
                                 "CMW16GX4M2C3200C16", 8192);
    CHECK(cmw.brand == RamBrand::Corsair, "CMW Corsair brand");
    CHECK(cmw.rgbCapable, "CMW Vengeance RGB Pro RGB pehchana gaya");
    CHECK(cmw.status == RamStatus::Compatible,
          "CMW Vengeance RGB Pro COMPATIBLE");
    auto cmwNoMaker = classifyRamModule("DIMM 1", "",
                                        "CMW32GX4M2E3200C16", 16384);
    CHECK(cmwNoMaker.brand == RamBrand::Corsair && cmwNoMaker.rgbCapable &&
              cmwNoMaker.status == RamStatus::Compatible,
          "maker khaali ho tab bhi CMW pehchan");
    auto cmk = classifyRamModule("DIMM 1", "Corsair",
                                 "CMK16GX4M2B3200C16", 8192);
    CHECK(cmk.brand == RamBrand::Corsair && !cmk.rgbCapable,
          "plain CMK Vengeance LPX RGB nahi mana gaya");

    // --- HP OMEN descriptor + skeleton refuse ---
    const DriverFamilyDescriptor* omen = findDriverFamily("hp-omen");
    CHECK(omen != nullptr, "hp-omen family catalogue mein hai");
    if (omen) {
        CHECK(omen->vendorIds.size() == 1 && omen->vendorIds[0] == 0x03F0,
              "hp-omen vendor 0x03F0");
        CHECK(hasCategory(*omen, "keyboard"), "hp-omen keyboard category");
        CHECK(omen->exactIds.empty(),
              "hp-omen exactIds khaali (PID andaza nahi)");
        CHECK(!omen->protocolVerified, "hp-omen protocol verified nahi");
        CHECK(contains(omen->researchNote, "koi public SDK nahi"),
              "hp-omen note proprietary sach batata hai");
    }
    HpOmenDriver omenDriver(nullptr);
    DeviceRecord omenRec;
    omenRec.manufacturer = "HP";
    omenRec.category = "keyboard";
    omenRec.connection = "usb-hid";
    omenRec.vid = 0x03F0;
    omenRec.pid = 0x1234;
    omenRec.status = CompatibilityStatus::DetectedOnly;
    CHECK(!omenDriver.probe(omenRec, err),
          "hp-omen probe exact PID ke baghair haan nahi kehta");
    CHECK(!omenDriver.apply(omenRec, settings, err) && !err.empty(),
          "hp-omen apply saaf refuse, command nahi");
    CHECK(!omenDriver.restore(omenRec, err) && !err.empty(),
          "hp-omen restore saaf refuse");

    // --- Razer headset category descriptor + conflict ---
    const DriverFamilyDescriptor* razerFam = findDriverFamily("razer-rest");
    CHECK(razerFam && hasCategory(*razerFam, "headset") &&
              hasCategory(*razerFam, "keyboard") &&
              hasCategory(*razerFam, "mouse"),
          "razer-rest categories keyboard/mouse/headset");
    CHECK(razerFam && contains(razerFam->researchNote, "vendor peripheral lighting SDK REST") &&
              contains(razerFam->researchNote, "Peripheral Lighting Service"),
          "razer note SDK REST + Peripheral Lighting Service sach batata hai");
    const VendorAppInfo* periphSvc = findVendorAppByName("Peripheral Lighting Service");
    bool periphHeadset = false;
    if (periphSvc)
        for (const auto& hint : periphSvc->deviceHints)
            if (hint == "headset") periphHeadset = true;
    CHECK(periphHeadset, "Peripheral Lighting Service conflict row mein headset category");
    CHECK(findVendorAppByProcess("peripheral-lighting") != nullptr,
          "peripheral lighting category conflict catalogue mein");
    CHECK(findVendorAppByProcess("peripheral-lighting") != nullptr,
          "peripheral lighting category conflict catalogue mein");
    CHECK(findVendorAppByProcess("peripheral-lighting") != nullptr,
          "peripheral lighting category catalogue mein hai");

    // --- Universal adapters ---
    const AdapterDescriptor* razerAdapter = nullptr;
    const AdapterDescriptor* corsairAdapter = nullptr;
    const AdapterDescriptor* omenAdapter = nullptr;
    for (const auto& a : universalAdapters()) {
        if (a.id == "razer-rest") razerAdapter = &a;
        if (a.id == "corsair-sdk") corsairAdapter = &a;
        if (a.id == "hp-omen") omenAdapter = &a;
        CHECK(a.id == "asus-board-lighting" || !a.controllable,
              "ASUS ke ilawa koi adapter controllable nahi");
    }
    CHECK(razerAdapter && razerAdapter->status == CanonicalStatus::Compatible &&
              razerAdapter->detection && !razerAdapter->controllable,
          "razer-rest adapter COMPATIBLE, control band");
    CHECK(corsairAdapter &&
              corsairAdapter->status == CanonicalStatus::Compatible &&
              corsairAdapter->detection && !corsairAdapter->controllable,
          "corsair-sdk adapter COMPATIBLE, control band");
    CHECK(omenAdapter && omenAdapter->status == CanonicalStatus::DetectedOnly &&
              !omenAdapter->controllable,
          "hp-omen adapter DETECTED ONLY, control band");

    // --- Audit sakhti: bura session uri / ghair-loopback ---
    {
        auto evil = std::make_shared<MockTransport>();
        evil->replies = {
            {200, "{\"uri\":\"http://evil.example:54235/razer/vendor-sdk/x\"}"}};
        RazerRestDriver razerEvil(evil);
        CHECK(!razerEvil.initialize(err) && contains(err, "was not accepted"),
              "ghair-loopback session uri refuse");
        CHECK(!razerEvil.sessionActive(), "bura uri session nahi bana");
        CHECK(evil->requests.size() == 1,
              "bure uri par koi doosri request nahi gayi");
    }
    {
        auto crlf = std::make_shared<MockTransport>();
        crlf->replies = {
            {200, "{\"uri\":\"http://localhost:54235/x\\r\\nInjected: 1\"}"}};
        RazerRestDriver razerCrlf(crlf);
        CHECK(!razerCrlf.initialize(err),
              "CRLF wala session uri refuse");
    }
    {
        // Asal socket transport, lekin URL parse par hi refuse:
        // network tak baat jati hi nahi.
        SocketHttpTransport socketTransport(500);
        HttpResponse resp;
        CHECK(!socketTransport.send(
                  {"PUT", "http://192.168.1.1:54235/x", "{}"}, resp, err),
              "ghair-loopback host socket transport refuse");
        CHECK(!socketTransport.send(
                  {"PUT\\r\\nInjected: 1", "http://localhost:54235/x", "{}"},
                  resp, err),
              "method injection refuse");
        CHECK(!socketTransport.send(
                  {"PUT", "http://localhost:notaport/x", "{}"}, resp, err),
              "ghair-numeric port refuse");
        CHECK(!socketTransport.send(
                  {"PUT", "https://localhost:54235/x", "{}"}, resp, err),
              "https is client mein supported nahi, saaf refuse");
    }

    std::printf("sdk tests: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
