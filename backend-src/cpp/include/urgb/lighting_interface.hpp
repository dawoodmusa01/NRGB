#pragma once
#include "urgb/safety.hpp"  // InterfaceVoltage (existing validation enum)
#include <string>

namespace urgb {

// Phase 3 — 5V ARGB and 12V RGB are different electrical interfaces and
// are kept apart by the type system, not by a free-text label alone:
//   * 5V ARGB: 3-pin, addressable (per-LED data), 5 volts.
//   * 12V RGB: 4-pin, analog (one colour for the whole strip), 12 volts.
// Plugging/commanding one as the other can damage hardware, so every
// header command must name both sides and a mismatch (or an unknown
// side) is refused. There is deliberately no conversion that turns a
// 12V header into a 5V one or vice versa.
enum class LightingInterface { Unknown, Argb5V3Pin, Rgb12V4Pin };

// Strong wrappers: a function that takes an Argb5VHeader cannot be
// handed a Rgb12VHeader by accident; the compiler refuses it.
struct Argb5VHeader {
    static constexpr LightingInterface kInterface =
        LightingInterface::Argb5V3Pin;
    static constexpr int kVolts = 5;
    static constexpr int kPins = 3;
    static constexpr bool kAddressable = true;
    std::string id;
};
struct Rgb12VHeader {
    static constexpr LightingInterface kInterface =
        LightingInterface::Rgb12V4Pin;
    static constexpr int kVolts = 12;
    static constexpr int kPins = 4;
    static constexpr bool kAddressable = false;
    std::string id;
};

inline const char* toString(LightingInterface i) {
    switch (i) {
        case LightingInterface::Argb5V3Pin:
            return "5V ARGB (3-pin, addressable)";
        case LightingInterface::Rgb12V4Pin:
            return "12V RGB (4-pin, analog)";
        case LightingInterface::Unknown:
            return "UNKNOWN INTERFACE";
    }
    return "UNKNOWN INTERFACE";
}

// Short UI badge. The voltage is always in the label: a bare "RGB
// header" label is exactly how 5V/12V mistakes happen.
inline const char* interfaceBadge(LightingInterface i) {
    switch (i) {
        case LightingInterface::Argb5V3Pin: return "5V ARGB";
        case LightingInterface::Rgb12V4Pin: return "12V RGB";
        case LightingInterface::Unknown: return "UNKNOWN";
    }
    return "UNKNOWN";
}

inline InterfaceVoltage toInterfaceVoltage(LightingInterface i) {
    switch (i) {
        case LightingInterface::Argb5V3Pin:
            return InterfaceVoltage::V5Addressable;
        case LightingInterface::Rgb12V4Pin:
            return InterfaceVoltage::V12AnalogRgb;
        case LightingInterface::Unknown:
            return InterfaceVoltage::Unknown;
    }
    return InterfaceVoltage::Unknown;
}

inline LightingInterface fromInterfaceVoltage(InterfaceVoltage v) {
    switch (v) {
        case InterfaceVoltage::V5Addressable:
            return LightingInterface::Argb5V3Pin;
        case InterfaceVoltage::V12AnalogRgb:
            return LightingInterface::Rgb12V4Pin;
        case InterfaceVoltage::Unknown:
            return LightingInterface::Unknown;
    }
    return LightingInterface::Unknown;
}

// Label -> interface. Both signals present, or neither, is Unknown:
// guessing a voltage is never allowed.
inline LightingInterface identifyLightingInterface(const std::string& label) {
    return fromInterfaceVoltage(identifyVoltage(label));
}

// The one gate every header command passes. Refuses mismatch and
// refuses unknown on either side, with a plain-English reason.
inline bool validateHeaderCommand(LightingInterface header,
                                  LightingInterface attachedDevice,
                                  std::string& error) {
    if (header == LightingInterface::Unknown ||
        attachedDevice == LightingInterface::Unknown) {
        error = "Refused: header/device voltage is unknown (5V ARGB "
                "and 12V RGB are not interchangeable); nothing was sent.";
        return false;
    }
    if (header != attachedDevice) {
        error = std::string("Refused: ") + toString(attachedDevice) +
                " device on a " + toString(header) +
                " header; nothing was sent.";
        return false;
    }
    error.clear();
    return true;
}

} // namespace urgb
