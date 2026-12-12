#pragma once
#include "urgb/device_state.hpp"  // OwnershipEvidence
#include "urgb/ownership.hpp"     // ConflictInfo (adapter ke liye)
#include <map>
#include <string>
#include <vector>

namespace urgb {

// Stage 5 — Vendor Conflict Manager.
// Usool (spec + Dawood ki hidayat):
// - Sirf vendor app chal raha hona conflict NAHI hai. Conflict tab hai jab
//   ownership ka saboot ho: verified vendor-owned ya exclusive-access
//   error. Ownership pata na chale to device read-only / safe mode mein
//   jata hai, poori app band nahi hoti.
// - Conflict device-level hai: sirf wohi device read-only, baaki chalte
//   rahen.
// - Is module mein vendor app ko band, disable ya uninstall karne ka
//   KOI function hai hi nahi — jaan boojh kar. Resolution hamesha safe
//   raasta hai: vendor app ke andar se ownership release karo (user khud
//   karega) ya device ko read-only rakho.
// Catalogue sirf pehchan ke liye hai (process/service naam); detection
// asal mein platform layer karti hai, ye module faisla karta hai.

struct VendorAppInfo {
    std::string name;                       // "MSI Center"
    std::string vendor;                     // "MSI"
    std::vector<std::string> processes;     // exe naam, ".exe" ke baghair
    std::vector<std::string> services;      // Windows service naam
    std::vector<std::string> deviceHints;   // kin categories se taluq ho sakta hai
    // RGB chalata hai ya nahi. MSI Afterburner / RTSS jaisi companion
    // apps monitoring/overclock karti hain, RGB nahi chalatin — un ke
    // chalne par app kabhi rukti nahi, unhein kabhi band nahi kiya
    // jata, aur un ke sensors/GPU settings ko haath nahi lagaya jata.
    bool controlsRgb = true;
    std::string note{};                     // pehchan ki wajah, UI/log ke liye
};
const std::vector<VendorAppInfo>& vendorAppCatalogue();
// Process/service naam se pehchan (case-insensitive, ".exe" ignore).
// Na mile to nullptr — andaza kabhi nahi lagaya jata.
const VendorAppInfo* findVendorAppByProcess(const std::string& processOrService);
const VendorAppInfo* findVendorAppByName(const std::string& name);

// Platform layer ki ek observation: kis app ke baare mein, kis device par,
// ownership ka kya saboot mila.
struct ConflictObservation {
    std::string application;       // catalogue naam ya khaali (process se pehchan hogi)
    std::string processOrService;
    std::string deviceId;
    OwnershipEvidence evidence = OwnershipEvidence::VendorAppRunningOnly;
    std::string detail;            // backend ki asal wajah, jaisi mili
};

enum class ConflictVerdict {
    NoConflict,              // verified free — aage barh sakte hain
    RunningOnlyNotConflict,  // app chal raha hai, saboot nahi — conflict nahi
    CompanionAppNotConflict, // Afterburner/RTSS jaisi non-RGB app — kabhi conflict nahi
    ConflictReadOnly,        // saboot ke saath conflict — device read-only
    UnknownOwnershipReadOnly // ownership pata nahi — ehtiyaatan read-only
};
// Process/service companion (non-RGB) app hai ya nahi, masalan
// MSIAfterburner.exe / RTSS.exe. Aisi app ke saath app saath-saath
// chalti hai; usay tang karne ka koi raasta is module mein nahi.
bool isCompanionApp(const std::string& processOrService);
const char* toString(ConflictVerdict v);

// Device-level conflict record: UI yehi dikhayegi.
struct DeviceConflictRecord {
    std::string application;
    std::string processOrService;
    std::string deviceId;
    std::string reason;
    std::string currentOwner;      // "vendor", "unknown", "us", "none"
    std::string resolution;        // safe options, vendor ko haath nahi
    std::vector<std::string> safeRecovery;  // kadam-ba-kadam safe raasta
    OwnershipEvidence evidence = OwnershipEvidence::UnknownOwnership;
    bool readOnly = true;
};

// Platform layer ke asal facts se ownership evidence. UI hamesha
// UnknownOwnership bhej kar Check Again par atki na rahe: jo facts
// asal mein maloom hon woh yahan do, faisla core karega.
// - exclusive-access error / backend vendor-owned: asal conflict.
// - backend verified-free: free.
// - koi vendor app/service chal hi nahi raha AUR device identity
//   probe ka jawab de raha hai: malik maujood hi nahi, verified free.
// - vendor app chal raha hai lekin aur saboot nahi: running-only
//   (conflict nahi, lekin safe mode se nikalne ka saboot bhi nahi).
// - kuch maloom nahi: UnknownOwnership, write kabhi nahi.
struct OwnershipProbeFacts {
    bool vendorAppRunning = false;
    bool vendorServiceRunning = false;
    bool exclusiveAccessError = false;
    bool backendReportsVendorOwned = false;
    bool backendReportsFree = false;
    bool identityProbeResponded = false;
};
OwnershipEvidence evidenceFromFacts(const OwnershipProbeFacts& facts);

class ConflictManager {
public:
    // Observation par faisla. Running-only par record nahi banta aur
    // device read-only nahi hota. VerifiedFree purana record saaf kar
    // deta hai (lekin ownership khud nahi leta — user dobara select
    // karega, SelectionManager.checkAgain wala usool).
    ConflictVerdict observe(const ConflictObservation& obs);
    bool hasConflict(const std::string& deviceId) const;
    bool isReadOnly(const std::string& deviceId) const;
    // Is device par command ja sakta hai ya nahi (sirf conflict ki had tak;
    // status/ownership ke baaki gate apni jagah hain).
    bool mayWrite(const std::string& deviceId) const { return !isReadOnly(deviceId); }
    const DeviceConflictRecord* record(const std::string& deviceId) const;
    std::vector<DeviceConflictRecord> records() const;
    void clear(const std::string& deviceId);
    void clearAll();
    // Existing OwnershipManager/SelectionManager ke saath jodne ke liye.
    static ConflictInfo toConflictInfo(const DeviceConflictRecord& rec);

private:
    std::map<std::string, DeviceConflictRecord> records_;
};

} // namespace urgb
