#include "urgb/peripheral_drivers.hpp"

namespace urgb {

bool parseMouseConfig(const std::vector<uint8_t>& config, MouseConfigInfo& out) {
    // Layout verified by prototype config read: effect at 53,
    // brightness byte at 56, color R/G/B at 57/59/58 (note G/B order).
    // Poora 520-byte feature report lazmi hai; aadha config verified
    // layout ka saboot nahi. Fail par purani parsed halat saaf.
    out = MouseConfigInfo{};
    if (config.size() < 520) return false;
    out.effect = config[53];
    out.brightnessByte = config[56];
    out.color = {config[57], config[59], config[58]};
    out.parsed = true;
    return true;
}

bool GloriousMouseDriver::probe(const DeviceRecord& device, std::string& error) {
    // Sirf DETECTED ONLY mouse record; supported dawa wala record is
    // driver ka nahi (write band hai, claim jhoota hoga).
    if (device.vid == kVid && device.pid == kPid &&
        device.category == "mouse" && device.connection == "usb-hid" &&
        !mayReceiveCommands(device.status))
        return true;
    error = "not the verified Mouse record";
    return false;
}

bool GloriousMouseDriver::present() {
    return transport_ && transport_->find(kVid, kPid) != nullptr;
}

bool GloriousMouseDriver::readConfig(MouseConfigInfo& out, std::string& error) {
    if (!transport_) { error = "no HID transport on this platform"; return false; }
    const HidDeviceInfo* ctrl = nullptr;
    const HidDeviceInfo* data = nullptr;
    auto devices = transport_->enumerate();
    int ctrlCount = 0, dataCount = 0;
    for (const auto& d : devices) {
        if (d.vid != kVid || d.pid != kPid) continue;
        if (d.featureReportLength >= 520) { data = &d; ++dataCount; }
        else if (d.featureReportLength >= 6) { ctrl = &d; ++ctrlCount; }
    }
    if (!ctrl || !data) { error = "mouse not found"; return false; }
    // Ek se zyada candidate interface ho to pehchan mashkook hai:
    // aakhri wala chup chaap chunna ghalat device par ja sakta hai.
    if (ctrlCount > 1 || dataCount > 1) {
        error = "mouse interface identity is not certain (several candidates)";
        return false;
    }
    HidDeviceInfo ctrlCopy = *ctrl, dataCopy = *data;
    auto ctrlSession = transport_->open(ctrlCopy, error);
    if (!ctrlSession) return false;
    auto dataSession = transport_->open(dataCopy, error);
    if (!dataSession) return false;
    if (!ctrlSession->setFeature({0x05, 0x11, 0, 0, 0, 0}, error)) return false;
    std::vector<uint8_t> config;
    if (!dataSession->getFeature(0x04, 520, config, error)) return false;
    if (!parseMouseConfig(config, out)) { error = "mouse config was not understood"; return false; }
    return true;
}

bool GloriousMouseDriver::apply(const DeviceRecord& device, const EffectSettings&,
                                std::string& error) {
    if (!probe(device, error)) return false;
    // Writing writes the mouse EEPROM. Disabled until a careful test
    // with Dawood present and a config backup taken first.
    error = "mouse writes are disabled for now (test pending, EEPROM caution)";
    return false;
}

bool GloriousMouseDriver::restore(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    error = "mouse restore is not supported; lighting left as it is";
    return false;
}

bool BloodyKeyboardDriver::probe(const DeviceRecord& device, std::string& error) {
    if (device.vid == kVid && device.pid == kPid &&
        device.category == "keyboard" && device.connection == "usb-hid" &&
        !mayReceiveCommands(device.status))
        return true;
    error = "not the Bloody MS68 record";
    return false;
}

bool BloodyKeyboardDriver::present() {
    return transport_ && transport_->find(kVid, kPid) != nullptr;
}

bool BloodyKeyboardDriver::apply(const DeviceRecord& device, const EffectSettings&,
                                 std::string& error) {
    if (!probe(device, error)) return false;
    error = "keyboard is not supported yet (protocol undocumented, capture research pending)";
    return false;
}

bool BloodyKeyboardDriver::restore(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    error = "keyboard is not supported yet; it stays on its own Fn effects";
    return false;
}

// ------------------------------------------------------------------
// Protocol-family skeletons. Descriptor exactIds data file ke
// identificationRecords se milte hain (test ye milan jaanchta hai).
// protocolVerified sab ke liye false hai: koi family asal hardware
// par verified nahi, is liye koi skeleton command nahi bhejta.
// ------------------------------------------------------------------
const std::vector<DriverFamilyDescriptor>& driverFamilyCatalog() {
    static const std::vector<DriverFamilyDescriptor> catalog = {
        {"asus-board-lighting-usb", "ASUS motherboard lighting (other controllers)", "ASUS", "motherboard onboard lighting",
         {"motherboard", "aio"}, {0x0B05},
         {{0x0B05, 0x18F3}, {0x0B05, 0x1936}, {0x0B05, 0x1939}, {0x0B05, 0x1988}, {0x0B05, 0x1AA6}, {0x0B05, 0x1BED}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Verified 19AF is handled by the real BoardLightingDriver and never claimed here; sibling PIDs stay identification-only."},
        {"asus-rog-peripherals", "ASUS ROG peripherals", "ASUS", "motherboard onboard lighting",
         {"keyboard", "mouse", "monitor", "headset-stand", "laptop"}, {0x0B05},
         {{0x0B05, 0x1845}, {0x0B05, 0x1854}, {0x0B05, 0x1866}, {0x0B05, 0x1869}, {0x0B05, 0x1877}, {0x0B05, 0x189E}, {0x0B05, 0x18A0}, {0x0B05, 0x18B1}, {0x0B05, 0x18C5}, {0x0B05, 0x18CD}, {0x0B05, 0x18D9}, {0x0B05, 0x18DD}, {0x0B05, 0x190C}, {0x0B05, 0x1919}, {0x0B05, 0x1933}, {0x0B05, 0x1954}, {0x0B05, 0x1968}, {0x0B05, 0x197B}, {0x0B05, 0x197D}, {0x0B05, 0x197F}, {0x0B05, 0x1981}, {0x0B05, 0x198C}, {0x0B05, 0x1994}, {0x0B05, 0x19B6}, {0x0B05, 0x19B9}, {0x0B05, 0x19BB}, {0x0B05, 0x1A05}, {0x0B05, 0x1A70}, {0x0B05, 0x1C8D}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "ROG peripheral identification only; per-model protocol unverified here."},
        {"msi-board", "MSI motherboard lighting", "MSI", "Motherboard Lighting Service",
         {"motherboard", "monitor", "keyboard", "laptop"}, {0x1462, 0x0DB0, 0x1770, 0x1038},
         {{0x0DB0, 0x0076}, {0x1038, 0x1122}, {0x1038, 0x1161}, {0x1462, 0x1601}, {0x1462, 0x1720}, {0x1462, 0x3FA4}, {0x1462, 0x7B12}, {0x1462, 0x7B16}, {0x1462, 0x7B17}, {0x1462, 0x7B18}, {0x1462, 0x7B50}, {0x1462, 0x7B85}, {0x1462, 0x7B92}, {0x1462, 0x7B93}, {0x1462, 0x7C02}, {0x1462, 0x7C34}, {0x1462, 0x7C35}, {0x1462, 0x7C36}, {0x1462, 0x7C37}, {0x1462, 0x7C56}, {0x1462, 0x7C59}, {0x1462, 0x7C60}, {0x1462, 0x7C67}, {0x1462, 0x7C71}, {0x1462, 0x7C73}, {0x1462, 0x7C75}, {0x1462, 0x7C76}, {0x1462, 0x7C77}, {0x1462, 0x7C79}, {0x1462, 0x7C80}, {0x1462, 0x7C81}, {0x1462, 0x7C82}, {0x1462, 0x7C83}, {0x1462, 0x7C84}, {0x1462, 0x7C86}, {0x1462, 0x7C87}, {0x1462, 0x7C90}, {0x1462, 0x7C91}, {0x1462, 0x7C94}, {0x1462, 0x7C95}, {0x1462, 0x7D75}, {0x1462, 0x7D76}, {0x1462, 0x7E03}, {0x1770, 0xFF00}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Board-code PIDs and the newer common 0DB0:0076 ID; zone layout cannot be proven from VID/PID alone. Motherboard Lighting Service coexistence rule applies."},
        {"gigabyte-board", "Gigabyte onboard lighting", "Gigabyte", "onboard lighting",
         {"motherboard"}, {0x048D, 0x1044},
         {{0x048D, 0x5702}, {0x048D, 0x5711}, {0x048D, 0x8297}, {0x048D, 0x8950}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "ITE controller family; 5V ARGB vs 12V RGB header identity must be proven per board first."},
        {"asrock-board", "ASRock onboard lighting", "ASRock", "onboard lighting sync",
         {"motherboard", "led-strip"}, {0x26CE},
         {{0x26CE, 0x01A2}, {0x26CE, 0x01A6}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Controller IDs shared across boards; zone layout board-specific and unverified."},
        {"razer-rest", "Razer peripheral lighting", "Razer", "vendor peripheral lighting",
         {"keyboard", "mouse", "headset", "mousepad"}, {0x1532},
         {{0x1532, 0x0043}, {0x1532, 0x005C}, {0x1532, 0x0064}, {0x1532, 0x006E}, {0x1532, 0x0078}, {0x1532, 0x007A}, {0x1532, 0x007B}, {0x1532, 0x0084}, {0x1532, 0x0085}, {0x1532, 0x008A}, {0x1532, 0x0099}, {0x1532, 0x0203}, {0x1532, 0x0221}, {0x1532, 0x0226}, {0x1532, 0x0227}, {0x1532, 0x0228}, {0x1532, 0x0241}, {0x1532, 0x0243}, {0x1532, 0x024E}, {0x1532, 0x0257}, {0x1532, 0x026B}, {0x1532, 0x026C}, {0x1532, 0x0287}, {0x1532, 0x0A24}, {0x1532, 0x0C02}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Official vendor peripheral lighting SDK REST driver hai (sdk_drivers.cpp, COMPATIBLE): Peripheral Lighting Service/vendor peripheral lighting connect chal raha ho to static/none keyboard/mouse/headset par jata hai; physical test baaki, matrix/zone layout unverified, custom matrix nahi bheja jata."},
        {"corsair-sdk", "Corsair peripheral devices", "Corsair", "Peripheral Lighting Service",
         {"controller", "aio", "keyboard", "mouse", "mousepad", "headset-stand", "case"}, {0x1B1C},
         {{0x1B1C, 0x0A34}, {0x1B1C, 0x0C0B}, {0x1B1C, 0x0C10}, {0x1B1C, 0x0C17}, {0x1B1C, 0x0C1A}, {0x1B1C, 0x0C1C}, {0x1B1C, 0x0C1E}, {0x1B1C, 0x0C23}, {0x1B1C, 0x0C3F}, {0x1B1C, 0x1B11}, {0x1B1C, 0x1B12}, {0x1B1C, 0x1B13}, {0x1B1C, 0x1B17}, {0x1B1C, 0x1B1E}, {0x1B1C, 0x1B20}, {0x1B1C, 0x1B2D}, {0x1B1C, 0x1B2E}, {0x1B1C, 0x1B2F}, {0x1B1C, 0x1B33}, {0x1B1C, 0x1B34}, {0x1B1C, 0x1B36}, {0x1B1C, 0x1B37}, {0x1B1C, 0x1B38}, {0x1B1C, 0x1B39}, {0x1B1C, 0x1B3B}, {0x1B1C, 0x1B3C}, {0x1B1C, 0x1B3D}, {0x1B1C, 0x1B3E}, {0x1B1C, 0x1B48}, {0x1B1C, 0x1B49}, {0x1B1C, 0x1B4F}, {0x1B1C, 0x1B55}, {0x1B1C, 0x1B5A}, {0x1B1C, 0x1B5C}, {0x1B1C, 0x1B5D}, {0x1B1C, 0x1B6B}, {0x1B1C, 0x1B6E}, {0x1B1C, 0x1B70}, {0x1B1C, 0x1B73}, {0x1B1C, 0x1B74}, {0x1B1C, 0x1B75}, {0x1B1C, 0x1B7C}, {0x1B1C, 0x1B7D}, {0x1B1C, 0x1B82}, {0x1B1C, 0x1B89}, {0x1B1C, 0x1B8B}, {0x1B1C, 0x1B93}, {0x1B1C, 0x1B9B}, {0x1B1C, 0x1BA0}, {0x1B1C, 0x1BA1}, {0x1B1C, 0x1BA4}, {0x1B1C, 0x1BAC}, {0x1B1C, 0x1BAD}, {0x1B1C, 0x1BAF}, {0x1B1C, 0x1BB3}, {0x1B1C, 0x1BB9}, {0x1B1C, 0x1BC4}, {0x1B1C, 0x1BC7}, {0x1B1C, 0x1BC9}, {0x1B1C, 0x1BED}, {0x1B1C, 0x1BF0}, {0x1B1C, 0x1BFD}, {0x1B1C, 0x1D00}, {0x1B1C, 0x1D04}, {0x1B1C, 0x2B01}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Official vendor peripheral lighting SDK raasta COMPATIBLE hai (sdk_drivers.cpp runtime DLL probe; headers/licence bundle verify nahi, apply refuse, physical test baaki). Commander-class devices also carry fan/temperature control. RAM SMBus se nahi, vendor peripheral lighting SDK se hi aayegi."},
        {"logitech-g", "Logitech G peripheral lighting", "Logitech", "Peripheral Lighting Service",
         {"keyboard", "mouse", "headset", "mousepad", "controller"}, {0x046D, 0x0738},
         {{0x046D, 0x0A5C}, {0x046D, 0x0A87}, {0x046D, 0x0A89}, {0x046D, 0x0AB5}, {0x046D, 0x4053}, {0x046D, 0x405D}, {0x046D, 0x405F}, {0x046D, 0x4067}, {0x046D, 0x4070}, {0x046D, 0x4079}, {0x046D, 0x407F}, {0x046D, 0x4086}, {0x046D, 0x4087}, {0x046D, 0x4099}, {0x046D, 0xAABD}, {0x046D, 0xC07D}, {0x046D, 0xC07E}, {0x046D, 0xC080}, {0x046D, 0xC081}, {0x046D, 0xC082}, {0x046D, 0xC083}, {0x046D, 0xC084}, {0x046D, 0xC085}, {0x046D, 0xC086}, {0x046D, 0xC087}, {0x046D, 0xC088}, {0x046D, 0xC08B}, {0x046D, 0xC08C}, {0x046D, 0xC08D}, {0x046D, 0xC090}, {0x046D, 0xC091}, {0x046D, 0xC095}, {0x046D, 0xC09D}, {0x046D, 0xC22A}, {0x046D, 0xC22D}, {0x046D, 0xC32B}, {0x046D, 0xC332}, {0x046D, 0xC336}, {0x046D, 0xC339}, {0x046D, 0xC33C}, {0x046D, 0xC342}, {0x046D, 0xC355}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Wired, receiver and HID++ generations differ; identification only."},
        {"steelseries-gg", "Peripheral Lighting Service", "SteelSeries", "peripheral lighting",
         {"keyboard", "mouse", "headset", "mousepad", "laptop"}, {0x1038},
         {{0x1038, 0x0616}, {0x1038, 0x1202}, {0x1038, 0x1206}, {0x1038, 0x1250}, {0x1038, 0x12AA}, {0x1038, 0x1394}, {0x1038, 0x150A}, {0x1038, 0x150D}, {0x1038, 0x1516}, {0x1038, 0x1518}, {0x1038, 0x151A}, {0x1038, 0x151E}, {0x1038, 0x1610}, {0x1038, 0x1612}, {0x1038, 0x1614}, {0x1038, 0x1618}, {0x1038, 0x161A}, {0x1038, 0x161C}, {0x1038, 0x1620}, {0x1038, 0x1622}, {0x1038, 0x1628}, {0x1038, 0x1630}, {0x1038, 0x1632}, {0x1038, 0x1634}, {0x1038, 0x1640}, {0x1038, 0x1642}, {0x1038, 0x1644}, {0x1038, 0x1646}, {0x1038, 0x1702}, {0x1038, 0x170C}, {0x1038, 0x1710}, {0x1038, 0x171A}, {0x1038, 0x1729}, {0x1038, 0x1814}, {0x1038, 0x1816}, {0x1038, 0x1824}, {0x1038, 0x1836}, {0x1038, 0x1838}, {0x1038, 0x183A}, {0x1038, 0x184C}, {0x1038, 0x1850}, {0x1038, 0x1852}, {0x1038, 0x1854}, {0x1038, 0x1858}, {0x1038, 0x185A}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Apex/Rival/Aerox identification only; protocol unverified here."},
        {"hyperx-lighting", "HyperX Peripheral Lighting Service", "HyperX", "Peripheral Lighting Service",
         {"keyboard", "mouse", "mousepad", "microphone"}, {0x0951, 0x03F0},
         {{0x03F0, 0x02B5}, {0x03F0, 0x038F}, {0x03F0, 0x0490}, {0x03F0, 0x058F}, {0x03F0, 0x0591}, {0x03F0, 0x08C2}, {0x03F0, 0x098C}, {0x03F0, 0x098F}, {0x03F0, 0x0C8E}, {0x03F0, 0x0CC2}, {0x03F0, 0x0F8B}, {0x03F0, 0x0F8D}, {0x03F0, 0x0F8F}, {0x0951, 0x16D3}, {0x0951, 0x16D7}, {0x0951, 0x16DC}, {0x0951, 0x16DE}, {0x0951, 0x16E1}, {0x0951, 0x16E2}, {0x0951, 0x16E4}, {0x0951, 0x16E5}, {0x0951, 0x16E6}, {0x0951, 0x1705}, {0x0951, 0x1711}, {0x0951, 0x171F}, {0x0951, 0x1727}, {0x0951, 0x1734}, {0x0951, 0x1741}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Kingston-era and HP-era IDs both appear. Owner's Cloud Core Wireless is audio-only here."},
        {"hp-omen", "HP OMEN", "HP", "vendor system lighting utility",
         {"keyboard"}, {0x03F0},
         {},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "DETECTED ONLY: koi public SDK nahi, vendor system lighting utility proprietary hai. Exact PID andaze se nahi likha gaya (exactIds khaali), is liye probe kabhi haan nahi kehta aur command kabhi nahi jata. Windows Dynamic Lighting (HID LampArray) kuch OMEN devices par ho sakta hai lekin yahan verify nahi hua."},
        {"cooler-master-fan-lighting", "Cooler Master fan lighting", "Cooler Master", "Cooling & Fan Lighting Service",
         {"controller", "fan", "aio", "cpu-cooler"}, {0x2516},
         {{0x2516, 0x0051}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Most lighting is header ARGB; USB models need per-model proof."},
        {"nzxt-cooling", "NZXT cooling devices", "NZXT", "vendor cooling utility",
         {"controller", "aio", "fan"}, {0x1E71},
         {{0x1E71, 0x2002}, {0x1E71, 0x2007}, {0x1E71, 0x200F}, {0x1E71, 0x2010}, {0x1E71, 0x2014}, {0x1E71, 0x2020}, {0x1E71, 0x2021}, {0x1E71, 0x2022}, {0x1E71, 0x3008}, {0x1E71, 0x300C}, {0x1E71, 0x300E}, {0x1E71, 0x3012}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Pump/fan control shares these interfaces; identification only."},
        {"lian-li-fan-lighting", "Lian Li Cooling & Fan Lighting Service", "Lian Li", "Cooling & Fan Lighting Service",
         {"fan", "controller", "cable"}, {0x0CF2},
         {{0x0CF2, 0x7750}, {0x0CF2, 0xA100}, {0x0CF2, 0xA101}, {0x0CF2, 0xA102}, {0x0CF2, 0xA103}, {0x0CF2, 0xA104}, {0x0CF2, 0xA200}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Uni Fan/Strimer controller identification only."},
        {"thermaltake-tt-rgb", "Thermaltake Cooling & Fan Lighting Service", "Thermaltake", "Cooling & Fan Lighting Service",
         {"fan", "controller", "aio"}, {0x264A},
         {},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "No exact model ID claimed yet. TOUGHRAM is SMBus RAM, out of scope."},
        {"glorious-core", "Glorious (other models)", "Glorious", "Peripheral Lighting Service",
         {"mouse", "keyboard"}, {0x258A, 0x22D4},
         {{0x22D4, 0x1503}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Verified Model O read path lives in GloriousMouseDriver; others identification only."},
        {"bloody-a4tech", "Bloody / A4Tech", "Bloody", "vendor keyboard utility",
         {"keyboard", "mouse", "mousepad"}, {0x1956, 0x09DA},
         {{0x09DA, 0x3666}, {0x09DA, 0x37EA}, {0x09DA, 0x39B6}, {0x09DA, 0x79EF}, {0x09DA, 0xFA10}, {0x09DA, 0xFA60}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "MS68 is UNSUPPORTED in BloodyKeyboardDriver; other models identification only."},
        {"hyte-nexus", "Hyte hub controller", "Hyte", "vendor hub utility",
         {"controller", "aio", "fan"}, {0x3402},
         {{0x3402, 0x0400}, {0x3402, 0x0904}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Hub/AIO identification only."},
        {"elgato-streamdeck", "Elgato Stream Deck", "Elgato", "Stream Deck",
         {"controller"}, {0x0FD9},
         {{0x0FD9, 0x0060}, {0x0FD9, 0x0063}, {0x0FD9, 0x006D}, {0x0FD9, 0x0080}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Key displays, not RGB lighting zones: UNSUPPORTED for lighting control."},
        {"holtek-oem", "Holtek-controller budget peripherals", "Holtek OEM", "vendor software (model dependent)",
         {"keyboard", "mouse"}, {0x04D9},
         {},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Budget brands share OEM controllers; brand/model unprovable from VID alone."},
        {"aoc-agon", "AOC AGON peripherals", "AOC", "vendor peripheral utility",
         {"keyboard", "mouse", "mousepad"}, {0x3938},
         {{0x3938, 0x1162}, {0x3938, 0x1178}, {0x3938, 0x1179}, {0x3938, 0x1229}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only."},
        {"alienware-dell", "Alienware / Dell lighting", "Alienware", "vendor system lighting utility",
         {"keyboard", "monitor", "laptop", "controller"}, {0x187C, 0x04F2},
         {{0x04F2, 0x1830}, {0x04F2, 0x1968}, {0x187C, 0x0550}, {0x187C, 0x0551}, {0x187C, 0x100E}, {0x187C, 0x1013}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only; laptop zones are model-specific."},
        {"obinslab-anne", "Obinslab Anne Pro", "Obinslab", "vendor keyboard utility",
         {"keyboard"}, {0x04D9, 0x3311},
         {{0x04D9, 0x8008}, {0x04D9, 0x8009}, {0x04D9, 0xA292}, {0x04D9, 0xA293}, {0x3311, 0xA297}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only."},
        {"arctic-rgb", "Arctic RGB controller", "Arctic", "vendor software",
         {"controller"}, {0x1A86},
         {{0x1A86, 0x7523}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Serial-class controller identification only."},
        {"areson-oem", "Areson OEM peripherals (ZET / Redragon class)", "Areson OEM", "vendor software (model dependent)",
         {"mouse"}, {0x25A7},
         {{0x25A7, 0xFA3F}, {0x25A7, 0xFA40}, {0x25A7, 0xFA48}, {0x25A7, 0xFA49}, {0x25A7, 0xFA7B}, {0x25A7, 0xFA7C}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Shared OEM controller; brand from exact PID only, protocol unverified."},
        {"cougar", "Cougar peripherals", "Cougar", "vendor peripheral software",
         {"keyboard", "mouse"}, {0x060B, 0x12CF},
         {{0x060B, 0x7010}, {0x12CF, 0x0412}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only."},
        {"creative-soundblaster", "Creative Sound BlasterX", "Creative", "vendor audio lighting utility",
         {"speaker", "controller"}, {0x041E},
         {{0x041E, 0x3256}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only."},
        {"cryorig", "Cryorig cooler lighting", "Cryorig", "vendor software",
         {"cpu-cooler"}, {0x1E71},
         {{0x1E71, 0x1712}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only."},
        {"drgb-airgoo", "DRGB / Airgoo LED controllers", "Airgoo", "vendor software",
         {"controller", "led-strip"}, {0x2486},
         {{0x2486, 0x3204}, {0x2486, 0x3216}, {0x2486, 0x3608}, {0x2486, 0x3616}, {0x2486, 0x3628}, {0x2486, 0x3636}, {0x2486, 0x3F08}, {0x2486, 0x3F16}, {0x2486, 0x3F28}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Standalone ARGB controllers; identification only, header voltage must be proven first."},
        {"instant-mouse-oem", "Instant-mouse OEM (budget mice)", "Instant OEM", "vendor software (model dependent)",
         {"mouse"}, {0x30FA},
         {{0x30FA, 0x1030}, {0x30FA, 0x1040}, {0x30FA, 0x1440}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Shared OEM mouse controller across budget brands; identification only."},
        {"intel-arc", "Intel Arc GPU lighting", "Intel", "vendor GPU utility",
         {"gpu"}, {0x2516},
         {{0x2516, 0x01B5}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "GPU lighting identification only; I2C/USB path unverified here."},
        {"clevo-ionico", "Clevo / Ionico laptop lighting", "Clevo", "vendor software",
         {"laptop", "keyboard"}, {0x048D},
         {{0x048D, 0x6005}, {0x048D, 0xCE00}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Laptop keyboard/lightbar identification only."},
        {"jginyue", "JGINYUE internal USB controllers", "JGINYUE", "vendor software",
         {"controller", "motherboard"}, {0x0416, 0x1A86},
         {{0x0416, 0xA125}, {0x1A86, 0xE30B}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only."},
        {"keychron-qmk", "Keychron / QMK keyboards", "Keychron", "vendor keyboard utility / open firmware",
         {"keyboard"}, {0x3434, 0x05AC},
         {{0x05AC, 0x024F}, {0x3434, 0x0100}, {0x3434, 0x0106}, {0x3434, 0x0110}, {0x3434, 0x0120}, {0x3434, 0x0130}, {0x3434, 0x0131}, {0x3434, 0x0140}, {0x3434, 0x0150}, {0x3434, 0x0160}, {0x3434, 0x0280}, {0x3434, 0x0800}, {0x3434, 0x0810}, {0x3434, 0x0820}, {0x3434, 0x0830}, {0x3434, 0x0850}, {0x3434, 0x0A00}, {0x3434, 0x0A30}, {0x3434, 0x0A40}, {0x3434, 0x0A50}, {0x3434, 0x0A70}, {0x3434, 0x0A80}, {0x3434, 0x0A90}, {0x3434, 0x0AA0}, {0x3434, 0x0AB3}, {0x3434, 0x0AD0}, {0x3434, 0x0AF0}, {0x3434, 0x0B10}, {0x3434, 0x0B20}, {0x3434, 0x0B30}, {0x3434, 0x0B40}, {0x3434, 0x0B50}, {0x3434, 0x0D21}, {0x3434, 0x0D30}, {0x3434, 0x0D40}, {0x3434, 0x0D50}, {0x3434, 0x0D80}, {0x3434, 0x0DA0}, {0x3434, 0x0E40}, {0x3434, 0x0E60}, {0x3434, 0x0E80}, {0x3434, 0x0EA0}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "QMK/VIA-class boards; per-model layout unverified, identification only."},
        {"lg-monitor", "LG monitor lighting", "LG", "vendor monitor utility",
         {"monitor"}, {0x043E},
         {{0x043E, 0x9A8A}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only."},
        {"lego-dimensions", "LEGO Dimensions Toypad", "LEGO", "none",
         {"controller"}, {0x0E6F},
         {{0x0E6F, 0x0241}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Toy base lighting; UNSUPPORTED scope, identification only."},
        {"lenovo-laptop", "Lenovo laptop lighting", "Lenovo", "vendor system utility",
         {"laptop", "keyboard"}, {0x048D},
         {{0x048D, 0xC955}, {0x048D, 0xC963}, {0x048D, 0xC965}, {0x048D, 0xC973}, {0x048D, 0xC975}, {0x048D, 0xC984}, {0x048D, 0xC985}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Zone layout model-specific; identification only."},
        {"mnt-reform", "MNT Reform keyboards", "MNT", "open firmware",
         {"keyboard"}, {0x1209},
         {{0x1209, 0x6D02}, {0x1209, 0x6D06}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Identification only."},
        {"sinowealth-oem", "Sinowealth OEM keyboards", "Sinowealth OEM", "vendor software (model dependent)",
         {"keyboard"}, {0x258A},
         {{0x258A, 0x0090}, {0x258A, 0x010C}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Shared OEM controller (Genesis/Glorious class); identification only."},
        {"sony-controller", "Sony DualShock / DualSense", "Sony", "vendor controller software",
         {"controller"}, {0x054C},
         {{0x054C, 0x05C4}, {0x054C, 0x09CC}, {0x054C, 0x0BA0}, {0x054C, 0x0CE6}, {0x054C, 0x0DF2}},
         FamilyTransportKind::UsbHid, -1, 0, 0, false, false, false, false,
         "Controller lightbar identification only; UNSUPPORTED lighting scope here."},
    };
    return catalog;
}

const DriverFamilyDescriptor* findDriverFamily(const std::string& familyId) {
    for (const auto& d : driverFamilyCatalog())
        if (d.familyId == familyId) return &d;
    return nullptr;
}

const char* toString(FamilyTransportKind t) {
    switch (t) {
        case FamilyTransportKind::UsbHid: return "usb-hid";
        case FamilyTransportKind::Smbus: return "smbus (band)";
        case FamilyTransportKind::I2c: return "i2c (unverified)";
        case FamilyTransportKind::Network: return "network (research)";
        case FamilyTransportKind::Serial: return "serial (research)";
        case FamilyTransportKind::HeaderOnly: return "header (motherboard controlled)";
    }
    return "unknown";
}

std::vector<const DriverFamilyDescriptor*> DetectorRegistry::matchCandidates(
    uint16_t vid, uint16_t pid, uint16_t usagePage, uint16_t usage) const {
    std::vector<const DriverFamilyDescriptor*> out;
    if (vid == 0 || pid == 0) return out;  // 0 pehchan nahi hai
    for (const auto& fam : catalog_) {
        // SMBus/I2C/network families HID enumeration se claim nahi
        // kartin; RAM hamesha out hai.
        if (fam.transport != FamilyTransportKind::UsbHid) continue;
        bool exact = false;
        for (const auto& id : fam.exactIds)
            if (id.first == vid && id.second == pid) exact = true;
        if (!exact) continue;
        // Usage criteria maloom ho to milna lazmi hai; maloom na ho
        // to dawa sirf VID/PID tak rehta hai.
        // Family ko usage maloom hai lekin enumerated device ka usage
        // maloom nahi (0) to match pakka nahi: unknown != match.
        if (fam.usagePage != 0 && fam.usagePage != usagePage) continue;
        if (fam.usage != 0 && fam.usage != usage) continue;
        out.push_back(&fam);
    }
    return out;
}

const DriverFamilyDescriptor* DetectorRegistry::unambiguousFamily(
    uint16_t vid, uint16_t pid, uint16_t usagePage, uint16_t usage) const {
    auto candidates = matchCandidates(vid, pid, usagePage, usage);
    // 0 ya 2+ dawedar: pehchan pakki nahi, koi claim nahi.
    return candidates.size() == 1 ? candidates[0] : nullptr;
}

bool SkeletonDriver::probe(const DeviceRecord& device, std::string& error) {
    // RAM/SMBus kabhi claim nahi, supported record kabhi claim nahi:
    // skeleton sirf apni family ke exact identification record ko
    // pehchanta hai, bas.
    if (device.category == "ram" || device.connection == "smbus") {
        error = descriptor_.displayName + ": RAM/SMBus out of scope hai";
        return false;
    }
    if (mayReceiveCommands(device.status)) {
        error = descriptor_.displayName +
                ": supported record skeleton driver ka nahi hai";
        return false;
    }
    for (const auto& id : descriptor_.exactIds)
        if (device.vid == id.first && device.pid == id.second) return true;
    error = descriptor_.displayName +
            ": exact model pehchan pakki nahi, dawa nahi kiya jata";
    return false;
}

bool SkeletonDriver::apply(const DeviceRecord& device, const EffectSettings&,
                           std::string& error) {
    std::string probeError;
    if (!probe(device, probeError)) {
        error = probeError;
        return false;
    }
    // Pehchan pakki hai, protocol nahi. Andaza command kabhi nahi:
    // transport khulta hi nahi, saaf wajah wapas jati hai.
    error = descriptor_.displayName +
            " protocol abhi verified nahi hai (identification only, "
            "command nahi bheja gaya)";
    return false;
}

bool SkeletonDriver::restore(const DeviceRecord& device, std::string& error) {
    std::string probeError;
    if (!probe(device, probeError)) {
        error = probeError;
        return false;
    }
    error = descriptor_.displayName +
            " restore supported nahi hai (protocol verified nahi); "
            "lighting waisi hi chhodi gayi";
    return false;
}

bool SkeletonDriver::present() {
    if (!transport_) return false;
    // Ek hi enumeration: find() har exact ID par poori enumeration
    // dobara karta tha (kuch families mein 60 dafa).
    auto devices = transport_->enumerate();
    for (const auto& d : devices)
        for (const auto& id : descriptor_.exactIds)
            if (d.vid == id.first && d.pid == id.second) return true;
    return false;
}

std::vector<std::shared_ptr<IDriver>> makeSkeletonDrivers(
    std::shared_ptr<IHidTransport> transport) {
    std::vector<std::shared_ptr<IDriver>> drivers;
    for (const auto& descriptor : driverFamilyCatalog())
        drivers.push_back(
            std::make_shared<SkeletonDriver>(descriptor, transport));
    return drivers;
}

} // namespace urgb
