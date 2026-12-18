// N/RGB Native SDK Engine Tests — Version 1.00
// Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.

#include "urgb/sdk_bridge.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

uint32_t u32(const std::vector<uint8_t>& b, size_t off) {
    return static_cast<uint32_t>(b[off]) |
           (static_cast<uint32_t>(b[off + 1]) << 8) |
           (static_cast<uint32_t>(b[off + 2]) << 16) |
           (static_cast<uint32_t>(b[off + 3]) << 24);
}

void pushU32(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}


}  // namespace

int main() {
    using namespace urgb::sdk;

    // 1. Oversized / malformed frame rejection
    {
        RawFrame frame;
        std::string err;
        assert(!FrameCodec::decode({1, 2, 3}, frame, err));
        std::vector<uint8_t> badMagic(16, 0);
        assert(!FrameCodec::decode(badMagic, frame, err));
        std::vector<uint8_t> tooBig = {'N', 'R', 'G', 'B', 0, 0, 0, 0,
                                       0,   0,   0,   0,   0, 0, 0, 1};
        assert(!FrameCodec::decode(tooBig, frame, err));
    }

    // 2. Empty detection => 0 controllers (never invent devices)
    SdkEngine engine;
    engine.loadDetectedDevices({});
    assert(engine.controllerCount() == 0);

    // 3. Load only detected devices with real probed counts & honest labels
    DetectedDevice asusBoard;
    asusBoard.backendId = "asus-board-lighting";
    asusBoard.isMotherboard = true;
    asusBoard.vid = 0x0B05;
    asusBoard.pid = 0x19AF;
    asusBoard.kind = DeviceKind::Motherboard;
    asusBoard.name = "ASUS TUF B850M-E WiFi";
    asusBoard.vendor = "ASUS";
    asusBoard.transport = "usb-hid";
    asusBoard.detectedZones = {
        {"onboard", "Onboard", ZoneLayout::Linear, 1, 16, 4}};

    DetectedDevice msiBoard;
    msiBoard.backendId = "msi-board";
    msiBoard.isMotherboard = true;
    msiBoard.vid = 0x1462;
    msiBoard.pid = 0x7B12;
    msiBoard.featureReportLength = 112;
    msiBoard.kind = DeviceKind::Motherboard;
    msiBoard.name = "MSI Test Motherboard Controller";
    msiBoard.vendor = "MSI";
    msiBoard.transport = "usb-hid";
    msiBoard.detectedZones = {
        {"jrgb1", "JRGB1 (12V)", ZoneLayout::Single, 1, 1, 1}};

    DetectedDevice ramStick;
    ramStick.backendId = "ram-smbus";
    ramStick.isMotherboard = false;
    ramStick.vid = 0x1B1C;
    ramStick.pid = 0x0001;
    ramStick.kind = DeviceKind::Memory;
    ramStick.name = "Detected DDR5 Module";
    ramStick.vendor = "SMBIOS";
    ramStick.transport = "smbus-blocked";
    ramStick.detectedZones = {
        {"dimm1", "DIMM 1", ZoneLayout::Linear, 0, 0, 8}};

    DetectedDevice gpuCard;
    gpuCard.backendId = "gpu-i2c";
    gpuCard.isMotherboard = false;
    gpuCard.vid = 0x3842;
    gpuCard.pid = 0x0960;
    gpuCard.kind = DeviceKind::Gpu;
    gpuCard.name = "EVGA GTX 960";
    gpuCard.vendor = "EVGA";
    gpuCard.transport = "i2c-blocked";
    gpuCard.detectedZones = {
        {"gpu", "GPU", ZoneLayout::Single, 1, 1, 1}};

    DetectedDevice mouse;
    mouse.backendId = "glorious-model-o";
    mouse.isMotherboard = false;
    mouse.vid = 0x258A;
    mouse.pid = 0x0036;
    mouse.kind = DeviceKind::Mouse;
    mouse.name = "Glorious Model O";
    mouse.vendor = "Glorious";
    mouse.transport = "usb-hid";
    mouse.detectedZones = {
        {"body", "Body RGB", ZoneLayout::Linear, 1, 10, 4}};

    engine.loadDetectedDevices({asusBoard, msiBoard, ramStick, gpuCard, mouse});
    assert(engine.controllerCount() == 5);
    assert(engine.controller(0)->state == urgb::motherboard::DriverState::Verified);
    assert(engine.controller(1)->state == urgb::motherboard::DriverState::Experimental);
    assert(engine.controller(2)->state == urgb::motherboard::DriverState::PendingCapture);
    assert(engine.controller(3)->state == urgb::motherboard::DriverState::PendingCapture);
    assert(engine.controller(4)->state == urgb::motherboard::DriverState::PendingCapture);

    urgb::motherboard::MockMotherboardTransport mock;

    // 4. Primary door: NRGB v1 handshake & PersistMode refusal
    {
        std::vector<uint8_t> p;
        pushU32(p, 1);
        auto reqBytes = FrameCodec::encode(0, CommandId::GetProtocolVersion, p);
        RawFrame req, resp;
        std::string err;
        assert(FrameCodec::decode(reqBytes, req, err));
        auto respBytes = engine.handleFrame(req, mock);
        assert(FrameCodec::decode(respBytes, resp, err));
        assert(u32(resp.payload, 0) == 1);

        auto persistBytes = FrameCodec::encode(1, CommandId::PersistMode, {});
        assert(FrameCodec::decode(persistBytes, req, err));
        auto persistResp = engine.handleFrame(req, mock);
        assert(FrameCodec::decode(persistResp, resp, err));
        assert(u32(resp.payload, 4) ==
               static_cast<uint32_t>(SdkStatus::NotAllowed));
    }

    // 5. LED state must NOT change on failure or refusal
    {
        std::vector<uint8_t> p;
        pushU32(p, 0);
        p.push_back(200);
        p.push_back(100);
        p.push_back(50);
        auto reqBytes = FrameCodec::encode(1, CommandId::ApplySingleLed, p);
        RawFrame req, resp;
        std::string err;
        assert(FrameCodec::decode(reqBytes, req, err));

        // Refused because ownerPresentConfirmed is false -> LED stays 0,0,0
        auto denied = engine.handleFrame(req, mock);
        assert(FrameCodec::decode(denied, resp, err));
        assert(u32(resp.payload, 4) ==
               static_cast<uint32_t>(SdkStatus::NotAllowed));
        assert(engine.controller(1)->leds[0].r == 0);

        // Transport fails -> LED must still stay 0,0,0
        engine.setOwnerPresentConfirmed(true);
        mock.failAtPacket = 0;
        auto failed = engine.handleFrame(req, mock);
        assert(FrameCodec::decode(failed, resp, err));
        assert(u32(resp.payload, 4) ==
               static_cast<uint32_t>(SdkStatus::NotAllowed));
        assert(engine.controller(1)->leds[0].r == 0);

        // Transport succeeds -> LED commits to 200,100,50
        mock.failAtPacket = -1;
        auto ok = engine.handleFrame(req, mock);
        assert(FrameCodec::decode(ok, resp, err));
        assert(u32(resp.payload, 4) == static_cast<uint32_t>(SdkStatus::Ok));
        assert(engine.controller(1)->leds[0].r == 200);
        assert(engine.controller(1)->leds[0].g == 100);
        assert(engine.controller(1)->leds[0].b == 50);
    }

    // 6. RAM, GPU, and PendingCapture mouse stay blocked even with ownerConfirmed
    for (uint32_t idx : {2u, 3u, 4u}) {
        std::vector<uint8_t> p;
        pushU32(p, 0);
        p.push_back(10);
        p.push_back(20);
        p.push_back(30);
        auto reqBytes = FrameCodec::encode(idx, CommandId::ApplySingleLed, p);
        RawFrame req, resp;
        std::string err;
        assert(FrameCodec::decode(reqBytes, req, err));
        auto r = engine.handleFrame(req, mock);
        assert(FrameCodec::decode(r, resp, err));
        assert(u32(resp.payload, 4) ==
               static_cast<uint32_t>(SdkStatus::NotAllowed));
        assert(engine.controller(idx)->leds[0].r == 0);
    }

    // 7. Second door: compatibility translator works through same safety gates
    {
        std::vector<uint8_t> compatReq = {'O', 'R', 'G', 'B'};
        pushU32(compatReq, 1);     // controller 1 (msi-board)
        pushU32(compatReq, 1052);  // compat single LED update
        pushU32(compatReq, 8);     // payload size
        pushU32(compatReq, 0);     // led index 0
        compatReq.push_back(11);
        compatReq.push_back(22);
        compatReq.push_back(33);
        compatReq.push_back(0);
        assert(CompatTranslator::isCompatFrame(compatReq));

        std::string err;
        auto resp = CompatTranslator::processBytes(engine, compatReq, mock, err);
        assert(err.empty());
        assert(CompatTranslator::isCompatFrame(resp));
        assert(u32(resp, 20) == static_cast<uint32_t>(SdkStatus::Ok));
        assert(engine.controller(1)->leds[0].r == 11);
        assert(engine.controller(1)->leds[0].g == 22);
        assert(engine.controller(1)->leds[0].b == 33);
    }

    std::cout << "test_sdk_bridge: ALL PASSED (" << engine.controllerCount()
              << " detected devices, two-door + atomic LED state verified)\n";
    return 0;
}
