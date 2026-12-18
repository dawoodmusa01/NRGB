#pragma once
#include <string>

namespace urgb {

// N/RGB blueprint device states. CONTROL ACTIVE sirf tab dikhta hai jab
// asal hardware write kamyab ho kar control establish ho jaye; sirf tick
// ya ownership milne par halat SELECTED hai, CONTROL ACTIVE nahi.
enum class DeviceUiState {
    Detected,
    Selected,
    ControlActive,
    Deselected,
    DefaultFirmwareControl,
    ConflictDetected,
    SafeMode,
    Unsupported,
    Disconnected,
    UnknownOwnership
};

inline const char* toString(DeviceUiState s) {
    switch (s) {
        case DeviceUiState::Detected: return "DETECTED";
        case DeviceUiState::Selected: return "SELECTED";
        case DeviceUiState::ControlActive: return "CONTROL ACTIVE";
        case DeviceUiState::Deselected: return "DESELECTED";
        case DeviceUiState::DefaultFirmwareControl: return "DEFAULT/FIRMWARE CONTROL";
        case DeviceUiState::ConflictDetected: return "CONFLICT DETECTED";
        case DeviceUiState::SafeMode: return "SAFE MODE";
        case DeviceUiState::Unsupported: return "UNSUPPORTED";
        case DeviceUiState::Disconnected: return "DISCONNECTED";
        case DeviceUiState::UnknownOwnership: return "UNKNOWN OWNERSHIP";
    }
    return "UNKNOWN OWNERSHIP";
}

// Restoration ki sachhi halat. Verified na ho to Confirmed kabhi nahi.
enum class RestorationState { Confirmed, Unconfirmed, Unsupported };

inline const char* toString(RestorationState s) {
    switch (s) {
        case RestorationState::Confirmed: return "Confirmed";
        case RestorationState::Unconfirmed: return "Unconfirmed";
        case RestorationState::Unsupported: return "Unsupported";
    }
    return "Unconfirmed";
}

// Ownership ka saboot. Sirf Motherboard Lighting Service chal raha hona conflict ka saboot
// NAHI hai; asal conflict verified ownership check, backend status ya
// exclusive-access error se hi pakka hota hai. Ownership pata na chale to
// us device ke liye SAFE MODE (poori app band nahi).
enum class OwnershipEvidence {
    VerifiedFree,             // verified check: device azaad hai
    VerifiedVendorOwned,      // verified check: vendor (Motherboard Lighting Service) ke paas hai
    ExclusiveAccessConflict,  // backend ne exclusive-access error diya
    UnknownOwnership,         // ownership safely pata nahi chal saka
    VendorAppRunningOnly      // Motherboard Lighting Service chal raha hai, bas yehi pata hai
};

inline const char* toString(OwnershipEvidence e) {
    switch (e) {
        case OwnershipEvidence::VerifiedFree: return "verified free";
        case OwnershipEvidence::VerifiedVendorOwned: return "verified vendor-owned";
        case OwnershipEvidence::ExclusiveAccessConflict: return "exclusive-access conflict";
        case OwnershipEvidence::UnknownOwnership: return "unknown ownership";
        case OwnershipEvidence::VendorAppRunningOnly: return "vendor app running only";
    }
    return "unknown ownership";
}

// Safe mode ki tafseel jo UI dikhayegi. Restoration verified na ho to
// success ka dawa kabhi nahi.
struct SafeModeInfo {
    bool active = false;
    bool unknownOwnership = false;  // wajah unknown ownership hai ya asal conflict
    std::string application;        // masalan "Motherboard Lighting Service"
    std::string reason;
    // Screen par dikhne wala title. Khaali ho to purana MSI/unknown
    // wala title banta hai; galti wale safe mode ka apna title hai
    // ("SAFE MODE — ISSUE DETECTED" / motherboard par control band).
    std::string title;
    RestorationState restoration = RestorationState::Unconfirmed;
    int cancelledWrites = 0;
};

} // namespace urgb
