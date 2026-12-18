// Own-code driver tests (2026-12-14): motherboard families, HP OMEN
// 30L, Bloody B820R, pending-capture refusals, RAM/GPU gate-closed.
// Mock transport only — ye software ka saboot hai, hardware ka nahi.
// Golden bytes are our builders' expected output from protocol facts.
#include "urgb/motherboard_drivers.hpp"
#include "urgb/own_drivers.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace urgb;
namespace mb = urgb::motherboard;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

static mb::LightingRequest req(const char* zone, const char* effect,
                               RgbColor c) {
    mb::LightingRequest r;
    r.zoneId = zone;
    r.effect = effect;
    r.color = c;
    return r;
}

int main() {
    // --- Family states honest ---
    CHECK(mb::findFamily("asus-board-lighting")->state == mb::DriverState::Verified,
          "ASUS VERIFIED");
    for (const char* id : {"msi-board", "gigabyte-board", "asrock-board"}) {
        const auto* f = mb::findFamily(id);
        CHECK(f && f->state == mb::DriverState::Experimental &&
                  f->packetBuilderImplemented && !f->verified,
              "implemented family EXPERIMENTAL, VERIFIED dawa nahi");
    }
    const auto* colorful = mb::findFamily("colorful-board");
    CHECK(colorful && colorful->state == mb::DriverState::PendingCapture &&
              !colorful->packetBuilderImplemented,
          "Colorful pending capture, invented template nahi");
    CHECK(mb::identitiesFor("msi-board").size() == 40, "MSI 40 identities");
    CHECK(mb::identitiesFor("gigabyte-board").size() == 4, "Gigabyte 4 ITE ids");
    CHECK(mb::identitiesFor("asrock-board").size() == 1, "ASRock USB id");
    CHECK(mb::identitiesFor("colorful-board").empty(), "Colorful identity guess nahi");

    // --- MSI 185 golden: jrainbow1 static pure yellow ---
    {
        std::vector<mb::Packet> pkts;
        std::string err;
        const auto* id = mb::matchIdentity("msi-board", 0x1462, 0x7D75);
        CHECK(id != nullptr, "MSI B650 identity match");
        auto r = req("jrainbow1", "static", {255, 255, 0});
        CHECK(mb::buildPackets("msi-board", *id, 185, r, pkts, err),
              "MSI 185 packet banta hai");
        CHECK(pkts.size() == 1 && pkts[0].bytes.size() == 185 &&
                  pkts[0].featureReport && pkts[0].bytes[0] == 0x52,
              "MSI 185 size/report");
        const auto& b = pkts[0].bytes;
        CHECK(b[31] == 1 && b[32] == 255 && b[33] == 255 && b[34] == 0,
              "MSI jrainbow1 mode+pure yellow exact");
        CHECK(b[35] == (1 | (10 << 2)), "MSI speed/brightness flags");
        CHECK(b[39] == 0x80, "MSI custom colour flag");
        CHECK(b[41] == 100, "MSI rainbow record led-count byte");
        CHECK(b[184] == 0, "MSI save-to-flash hamesha 0 (volatile)");
        CHECK(b[1] == 0, "MSI read-back baghair baaki zones off");
    }
    // MSI preserve current packet zones
    {
        std::vector<mb::Packet> pkts;
        std::string err;
        const auto* id = mb::matchIdentity("msi-board", 0x0DB0, 0x0076);
        auto r = req("jrgb1", "static", {255, 0, 0});
        r.currentPacket.assign(185, 0);
        r.currentPacket[74] = 1;  // onboard static, must survive
        CHECK(mb::buildPackets("msi-board", *id, 185, r, pkts, err),
              "MSI preserve packet");
        CHECK(pkts[0].bytes[74] == 1, "MSI untouched zone preserve");
        CHECK(pkts[0].bytes[1] == 1 && pkts[0].bytes[2] == 255,
              "MSI jrgb1 red");
    }
    // MSI 112 + unknown variant + wrong zone for variant
    {
        std::vector<mb::Packet> pkts;
        std::string err;
        const auto* id = mb::matchIdentity("msi-board", 0x1462, 0x7B12);
        CHECK(mb::buildPackets("msi-board", *id, 112,
                               req("onboard", "breathing", {0, 0, 255}),
                               pkts, err) &&
                  pkts[0].bytes.size() == 112 && pkts[0].bytes[41] == 2,
              "MSI 112 onboard breathing");
        CHECK(!mb::buildPackets("msi-board", *id, 999,
                                req("onboard", "static", {1, 2, 3}), pkts, err),
              "MSI unknown variant refuse");
        CHECK(!mb::buildPackets("msi-board", *id, 112,
                                req("jrgb2", "static", {1, 2, 3}), pkts, err),
              "MSI 112 me jrgb2 nahi, refuse");
    }
    // MSI 761 per-LED golden
    {
        std::vector<mb::Packet> pkts;
        std::string err;
        const auto* id = mb::matchIdentity("msi-board", 0x1462, 0x7E03);
        auto r = req("jargb2", "direct", {10, 20, 30});
        r.ledCount = 3;
        CHECK(mb::buildPackets("msi-board", *id, 761, r, pkts, err),
              "MSI 761 packet");
        const auto& b = pkts[0].bytes;
        CHECK(b.size() == 761 && b[0] == 0x51 && b[1] == 0x09 && b[2] == 0x04 &&
                  b[3] == 2 && b[6] == 3 && b[7] == 10 && b[8] == 20 &&
                  b[9] == 30 && b[16] == 0,
              "MSI 761 header+frame golden");
        auto noCount = req("jargb1", "direct", {1, 2, 3});
        CHECK(!mb::buildPackets("msi-board", *id, 761, noCount, pkts, err),
              "MSI 761 led-count guess nahi");
    }

    // --- Gigabyte golden: led1 static + apply; dled direct chunks ---
    {
        std::vector<mb::Packet> pkts;
        std::string err;
        const auto* id = mb::matchIdentity("gigabyte-board", 0x048D, 0x8297);
        CHECK(mb::buildPackets("gigabyte-board", *id, 0,
                               req("led1", "static", {255, 255, 0}), pkts, err),
              "Gigabyte effect packet");
        CHECK(pkts.size() == 2 && pkts[0].bytes.size() == 64 &&
                  pkts[0].bytes[0] == 0xCC && pkts[0].bytes[1] == 0x20 &&
                  pkts[0].bytes[2] == 1 && pkts[0].bytes[11] == 1 &&
                  pkts[0].bytes[12] == 255,
              "Gigabyte effect header golden");
        CHECK(pkts[0].bytes[14] == 0 && pkts[0].bytes[15] == 255 &&
                  pkts[0].bytes[16] == 255,
              "Gigabyte colour0 BGR pure yellow");
        CHECK(pkts[1].bytes[1] == 0x28 && pkts[1].bytes[2] == 1,
              "Gigabyte apply packet mask");
        auto direct = req("dled1", "direct", {0, 255, 0});
        direct.ledCount = 25;
        CHECK(mb::buildPackets("gigabyte-board", *id, 0, direct, pkts, err) &&
                  pkts.size() == 2,
              "Gigabyte direct 25 LED = 2 chunks");
        CHECK(pkts[0].bytes[1] == 0x58 && pkts[0].bytes[4] == 57 &&
                  pkts[1].bytes[2] == 57 && pkts[1].bytes[4] == 18,
              "Gigabyte direct chunk offset/count golden");
        CHECK(!mb::buildPackets("gigabyte-board", *id, 0,
                                req("dled3", "static", {1, 2, 3}), pkts, err),
              "Gigabyte dled3 IT8297 par refuse (IT5711 only)");
    }

    // --- ASRock golden: argb1 static GRB + rgswap + direct chunks ---
    {
        std::vector<mb::Packet> pkts;
        std::string err;
        const auto* id = mb::matchIdentity("asrock-board", 0x26CE, 0x01A2);
        CHECK(mb::buildPackets("asrock-board", *id, 0,
                               req("argb1", "static", {255, 128, 0}), pkts, err),
              "ASRock zone packet");
        const auto& b = pkts[0].bytes;
        CHECK(b.size() == 65 && b[0] == 0 && b[1] == 0x10 && b[3] == 2 &&
                  b[4] == 1 && b[5] == 128 && b[6] == 255 && b[7] == 0 &&
                  b[9] == 0xFF,
              "ASRock static GRB golden");
        auto swapped = req("rgb1", "static", {255, 128, 0});
        swapped.rgSwap = true;
        CHECK(mb::buildPackets("asrock-board", *id, 0, swapped, pkts, err) &&
                  pkts[0].bytes[5] == 255 && pkts[0].bytes[6] == 128 &&
                  pkts[0].bytes[3] == 0,
              "ASRock rgswap RGB + 12V zone alag");
        auto direct = req("argb1", "direct", {255, 0, 0});
        direct.ledCount = 40;
        CHECK(mb::buildPackets("asrock-board", *id, 0, direct, pkts, err) &&
                  pkts.size() == 3,
              "ASRock direct 40 LED chunks");
        CHECK(pkts[0].bytes[4] == 0xE3 && pkts[0].bytes[64] == 0x65 &&
                  pkts[1].bytes[4] == 0xE4,
              "ASRock direct chunk markers");
        bool commitSent = false;
        for (const auto& p : pkts)
            if (p.bytes.size() > 1 && p.bytes[1] == 0x12) commitSent = true;
        CHECK(!commitSent, "ASRock save-to-flash commit kabhi nahi");
    }

    // --- Apply path gates ---
    {
        mb::MockMotherboardTransport mock;
        mb::ApplyOptions noOwner;
        auto r = mb::applyLighting("msi-board", 0x1462, 0x7D75, 185,
                                   req("jrainbow1", "static", {255, 0, 0}),
                                   noOwner, mock);
        CHECK(!r.ok && mock.sent.empty(), "owner baghair zero writes");
        mb::ApplyOptions owner;
        owner.ownerPresentConfirmed = true;
        r = mb::applyLighting("msi-board", 0x1462, 0x9999, 185,
                              req("jrainbow1", "static", {255, 0, 0}), owner, mock);
        CHECK(!r.ok && mock.sent.empty(), "wrong identity zero writes");
        r = mb::applyLighting("msi-board", 0x1462, 0x7D75, 185,
                              req("jrainbow1", "static", {255, 0, 0}), owner, mock);
        CHECK(r.ok && r.packetsSent == 1 && mock.sent.size() == 1 &&
                  r.reason.find("EXPERIMENTAL") != std::string::npos,
              "MSI experimental apply mock par, label saaf");
        // Error stops: Gigabyte sends effect+apply; fail second.
        mb::MockMotherboardTransport failing;
        failing.failAtPacket = 1;
        r = mb::applyLighting("gigabyte-board", 0x048D, 0x8297, 0,
                              req("led1", "static", {0, 255, 0}), owner, failing);
        CHECK(!r.ok && r.packetsSent == 1 && failing.sent.size() == 1,
              "transport error par stop, retry nahi");
        // Colorful always refuses.
        mb::MockMotherboardTransport mock2;
        r = mb::applyLighting("colorful-board", 0x1234, 0x5678, 0,
                              req("onboard", "static", {1, 2, 3}), owner, mock2);
        CHECK(!r.ok && mock2.sent.empty(), "Colorful pending capture refuse");
        // Restore/off through same gate.
        r = mb::restoreOff("asrock-board", 0x26CE, 0x01A2, 0, "argb1",
                           owner, mock2);
        CHECK(r.ok && mock2.sent.size() == 1 && mock2.sent[0].bytes[4] == 0,
              "ASRock restore off mode 0");
    }

    // --- HP OMEN 30L golden + keyboard pending ---
    {
        std::vector<mb::Packet> pkts;
        std::string err;
        own::ColourRequest cr;
        cr.zoneId = "logo";
        cr.effect = "static";
        cr.color = {255, 255, 0};
        CHECK(own::buildDevicePackets("hp-omen-30l", cr, pkts, err),
              "HP OMEN 30L packet");
        const auto& b = pkts[0].bytes;
        CHECK(b.size() == 58 && b[0x02] == 0x12 && b[0x03] == 0x01 &&
                  b[0x08] == 255 && b[0x09] == 255 && b[0x0A] == 0 &&
                  b[0x30] == 100 && b[0x31] == 0x02 && b[0x36] == 1 &&
                  b[0x37] == 1,
              "HP OMEN 30L static golden");
        CHECK(!own::buildDevicePackets("hp-omen-keyboard", cr, pkts, err),
              "HP OMEN keyboard pending capture, guess nahi");
    }

    // --- Bloody B820R golden + MS68 pending ---
    {
        std::vector<mb::Packet> pkts;
        std::string err;
        own::ColourRequest cr;
        cr.effect = "static";
        cr.color = {255, 0, 0};
        CHECK(own::buildDevicePackets("bloody-b820r", cr, pkts, err),
              "Bloody B820R packets");
        CHECK(pkts.size() == 7 && pkts[0].bytes[8] == 1,
              "Bloody gain control pehle");
        CHECK(pkts[1].bytes[3] == 0x07 && pkts[1].bytes[6] == 255 &&
                  pkts[3].bytes[3] == 0x09 && pkts[3].bytes[6] == 0,
              "Bloody planar R/G golden");
        CHECK(!own::buildDevicePackets("bloody-ms68", cr, pkts, err),
              "Bloody MS68 pending capture, B820R packet assume nahi");
        mb::MockMotherboardTransport mock;
        cr.ownerPresentConfirmed = true;
        auto r = own::applyDevice("bloody-ms68", 0x1956, 0xBA11, cr, mock);
        CHECK(!r.ok && mock.sent.empty(), "MS68 apply refuse, zero writes");
    }

    // --- Glorious: backup gate, RGB only, pending capture ---
    {
        mb::MockMotherboardTransport mock;
        own::ColourRequest cr;
        cr.effect = "static";
        cr.color = {0, 255, 0};
        cr.ownerPresentConfirmed = true;
        auto r = own::applyDevice("glorious-model-o", 0x258A, 0x0036, cr, mock);
        CHECK(!r.ok && r.reason.find("backup") != std::string::npos &&
                  mock.sent.empty(),
              "Glorious backup baghair refuse");
        cr.profileBackupDone = true;
        r = own::applyDevice("glorious-model-o", 0x258A, 0x0036, cr, mock);
        CHECK(!r.ok && mock.sent.empty(),
              "Glorious template pending capture, invented packet nahi");
    }

    // --- RAM plan code-only, SPD hard-block, execute refuses ---
    {
        auto plan = own::buildRamColourPlan(0x5A, 0x20,
                                            {{255, 0, 0}, {0, 255, 0}}, 100);
        CHECK(plan.steps.size() == 6 && !plan.executableToday,
              "RAM plan banta hai, executable nahi");
        CHECK(!own::executeRamPlan(plan).ok, "RAM execute hamesha refuse");
        auto spd = own::buildRamColourPlan(0x52, 0x20, {{255, 0, 0}}, 100);
        CHECK(spd.steps.empty(), "SPD address hard-block");
    }

    // --- GPU detected only ---
    CHECK(own::gpuDrivers().size() == 4, "GPU vendor code maujood");
    CHECK(!own::applyGpuLighting("EVGA").ok, "GPU I2C write refuse");

    // --- NZXT / Logitech / SteelSeries RGB-only builders (1.00) ---
    {
        struct Expected { const char* id; uint16_t vid; uint16_t pid; };
        for (const auto& e : {Expected{"nzxt-hue2", 0x1E71, 0x2001},
                              Expected{"nzxt-fan-controller", 0x1E71, 0x2009},
                              Expected{"logitech-g203", 0x046D, 0xC092},
                              Expected{"logitech-g213", 0x046D, 0xC336},
                              Expected{"steelseries-arctis5", 0x1038, 0x12AA}}) {
            const auto* info = own::findDeviceDriver(e.id);
            CHECK(info && info->vid == e.vid && info->pid == e.pid &&
                      info->state == mb::DriverState::Experimental,
                  "ported device EXPERIMENTAL with exact VID/PID");
        }

        std::vector<mb::Packet> pkts;
        std::string err;
        own::ColourRequest cr;
        cr.effect = "static";
        cr.color = {255, 128, 0};

        // NZXT: two 64-byte LED packets + apply, channel mask 0x01 only.
        for (const char* id : {"nzxt-hue2", "nzxt-fan-controller"}) {
            CHECK(own::buildDevicePackets(id, cr, pkts, err), "NZXT packets build");
            CHECK(pkts.size() == 3 && pkts[0].bytes.size() == 64 &&
                      pkts[0].bytes[0] == 0x22 && pkts[0].bytes[1] == 0x10 &&
                      pkts[0].bytes[2] == 0x01 && pkts[0].bytes[4] == 255 &&
                      pkts[0].bytes[5] == 128 && pkts[0].bytes[6] == 0,
                  "NZXT first LED packet shape");
            CHECK(pkts[1].bytes[1] == 0x11 && pkts[1].bytes[2] == 0x01 &&
                      pkts[1].bytes[61] == 255,
                  "NZXT second LED packet shape (LED 39)");
            CHECK(pkts[2].bytes[0] == 0x22 && pkts[2].bytes[1] == 0xA0 &&
                      pkts[2].bytes[2] == 0x01 && pkts[2].bytes[4] == 0x01 &&
                      pkts[2].bytes[7] == 0x28,
                  "NZXT LED apply packet shape");
            bool tailZero = true;
            for (size_t i = 8; i < 64; ++i)
                if (pkts[2].bytes[i] != 0) tailZero = false;
            CHECK(tailZero, "NZXT apply writes no fan/pump fields");
        }
        // NZXT direct frame + unsupported zone/effect refuse.
        own::ColourRequest direct = cr;
        direct.effect = "direct";
        direct.frame = {{1, 2, 3}, {4, 5, 6}};
        CHECK(own::buildDevicePackets("nzxt-hue2", direct, pkts, err) &&
                  pkts[0].bytes[4] == 1 && pkts[0].bytes[7] == 4,
              "NZXT direct per-LED frame");
        own::ColourRequest badZone = cr;
        badZone.zoneId = "channel1";
        CHECK(!own::buildDevicePackets("nzxt-hue2", badZone, pkts, err) &&
                  pkts.empty() &&
                  err.find("PENDING CAPTURE") != std::string::npos,
              "NZXT unimplemented channel refuses PENDING CAPTURE");

        // G203 vendor peripheral lighting: 3 LED packets + apply, 20 bytes each.
        CHECK(own::buildDevicePackets("logitech-g203", cr, pkts, err),
              "G203 vendor peripheral lighting packets build");
        CHECK(pkts.size() == 4 && pkts[0].bytes.size() == 20 &&
                  pkts[0].bytes[0] == 0x11 && pkts[0].bytes[1] == 0xFF &&
                  pkts[0].bytes[2] == 0x12 && pkts[0].bytes[3] == 0x10 &&
                  pkts[0].bytes[4] == 0 && pkts[0].bytes[5] == 255 &&
                  pkts[0].bytes[6] == 128 && pkts[0].bytes[8] == 0xFF &&
                  pkts[2].bytes[4] == 2,
              "G203 vendor peripheral lighting LED packet shape");
        CHECK(pkts[3].bytes[3] == 0x70, "G203 vendor peripheral lighting apply packet");

        // G213: 5 zone packets, 20 bytes each.
        CHECK(own::buildDevicePackets("logitech-g213", cr, pkts, err),
              "G213 packets build");
        CHECK(pkts.size() == 5 && pkts[0].bytes.size() == 20 &&
                  pkts[0].bytes[0] == 0x11 && pkts[0].bytes[2] == 0x0C &&
                  pkts[0].bytes[3] == 0x3A && pkts[0].bytes[4] == 1 &&
                  pkts[0].bytes[5] == 0x01 && pkts[0].bytes[6] == 255 &&
                  pkts[0].bytes[9] == 0x02 && pkts[4].bytes[4] == 5,
              "G213 zone packet shape");

        // Arctis 5: init, init, colour, apply — 37 bytes each.
        CHECK(own::buildDevicePackets("steelseries-arctis5", cr, pkts, err),
              "Arctis 5 packets build");
        CHECK(pkts.size() == 4 && pkts[0].bytes.size() == 37 &&
                  pkts[0].bytes[0] == 0x06 && pkts[0].bytes[1] == 0x81 &&
                  pkts[0].bytes[4] == 0x22 && pkts[1].bytes[4] == 0x23,
              "Arctis 5 init packet shape");
        CHECK(pkts[2].bytes[1] == 0x8A && pkts[2].bytes[2] == 0x42 &&
                  pkts[2].bytes[7] == 255 && pkts[2].bytes[8] == 128 &&
                  pkts[2].bytes[10] == 0xFF && pkts[2].bytes[13] == 0xC8 &&
                  pkts[3].bytes[1] == 0x8A && pkts[3].bytes[7] == 0,
              "Arctis 5 colour/apply packet shape");

        // Animated effects are not guessed on any ported device.
        own::ColourRequest wave = cr;
        wave.effect = "wave";
        for (const char* id : {"nzxt-hue2", "nzxt-fan-controller",
                               "logitech-g203", "logitech-g213",
                               "steelseries-arctis5"}) {
            CHECK(!own::buildDevicePackets(id, wave, pkts, err) &&
                      pkts.empty() &&
                      err.find("PENDING CAPTURE") != std::string::npos,
                  "animated effect refuses PENDING CAPTURE");
        }

        // Apply path: owner-present gate and exact identity still hold.
        mb::MockMotherboardTransport mock;
        own::ColourRequest applyReq = cr;
        auto r = own::applyDevice("nzxt-hue2", 0x1E71, 0x2001, applyReq, mock);
        CHECK(!r.ok && mock.sent.empty(),
              "NZXT apply without owner confirmation sends nothing");
        applyReq.ownerPresentConfirmed = true;
        r = own::applyDevice("nzxt-hue2", 0x1E71, 0x2009, applyReq, mock);
        CHECK(!r.ok && mock.sent.empty(),
              "NZXT apply with wrong PID sends nothing");
        r = own::applyDevice("logitech-g213", 0x046D, 0xC336, applyReq, mock);
        CHECK(r.ok && r.packetsSent == 5 && mock.sent.size() == 5 &&
                  r.reason.find("EXPERIMENTAL") != std::string::npos,
              "G213 EXPERIMENTAL apply through owner gate");
    }

    std::printf("own-drivers checks=%d failures=%d\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
