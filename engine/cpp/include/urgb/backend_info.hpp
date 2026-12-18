#pragma once
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Backend support information for the Electron protocol's detect
// response: motherboard vendor classification, per-vendor support
// status, RAM brand support rows and the 12V RGB header status.
//
// Honesty contract (same as the rest of N/RGB):
//  - Only the verified ASUS motherboard lighting controller (USB HID 0B05:19AF) may
//    receive commands, and even that stays "partially-supported"
//    until every effect is visually confirmed on real hardware.
//  - MSI / Gigabyte / ASRock boards are "detected-only": the board
//    can be named from firmware strings, but no verified control
//    path exists here, so no command is ever sent to them.
//  - Colorful is "unknown": no verified identification/control path.
//  - 12V RGB headers are "detected-only": the probe can count them
//    (config table byte 0x03) but no 12V write is verified, so the
//    UI must keep them grey and no 12V command exists.
//  - RAM rows mirror ramBackends() exactly; "compatible" (Corsair)
//    still means vendor peripheral lighting service is required, the physical test is pending and
//    no command is sent today. No SMBus write exists anywhere.
// ---------------------------------------------------------------------------

namespace urgb {

// Classify a motherboard vendor from the firmware manufacturer and
// model strings (SMBIOS Type 2 / DMI). Returns one of "ASUS", "MSI",
// "Gigabyte", "ASRock", "Colorful", "Other" (a real board string
// that matches no known vendor) or "Unknown" (no usable string).
// Classification is naming only; it never grants control.
std::string classifyMotherboardVendor(const std::string& manufacturer,
                                      const std::string& model);

struct VendorSupportInfo {
    std::string name;    // ASUS / MSI / Gigabyte / ASRock / Colorful
    std::string status;  // partially-supported / detected-only / unknown
    std::string note;    // honest explanation for the UI
};
// Fixed order: ASUS, MSI, Gigabyte, ASRock, Colorful.
std::vector<VendorSupportInfo> motherboardVendorSupport();

struct RamBrandSupportInfo {
    std::string brand;   // as ramBackends() names it (CORSAIR, ...)
    std::string family;
    std::string status;  // compatible / detected-only / unsupported
    std::string note;
};
// One row per ramBackends() entry, statuses unchanged.
std::vector<RamBrandSupportInfo> ramBrandSupport();

// 12V RGB header status word for the protocol. Always
// "detected-only" until a 12V write is verified on real hardware.
const char* rgb12vStatusText();

// Explicit controllable capability for the detect response (0.14.2).
// Detection alone is never proof of a writable path: channels are
// listed only when the controller identity probe verified
// (probeOk) and control is neither in ownership safe mode nor
// halted. "onboard" is listed only when mainboard LEDs were
// counted; a board with none exposes just argb1..argbN. In every
// other case the list is empty, so the UI cannot enable Apply from
// detection alone.
std::vector<std::string> controllableChannelsFor(bool probeOk,
                                                 bool safeMode,
                                                 bool halted,
                                                 int mainboardLeds,
                                                 int argbChannels);

// Backend line-JSON protocol (v1.0.0). The version is reported in
// ping/detect and every new read operation so the Electron side can
// tell exactly which contract a backend binary speaks. Existing
// commands (ping/detect/apply/restore/custom-apply/profile-*) are
// unchanged; getCapabilities/getDevices/getEffects/getStatus/
// getConflicts are read-only additions and releaseOwnership only
// drops local selection/ownership state - it sends no lighting
// command and never clears a halt or safe mode.
const char* backendProtocolVersion();
std::vector<std::string> backendOperations();
bool isBackendOperation(const std::string& name);
// True only for operations that can send a lighting command (and
// therefore must go through the full safety gate).
bool backendOperationWritesLighting(const std::string& name);

}  // namespace urgb
