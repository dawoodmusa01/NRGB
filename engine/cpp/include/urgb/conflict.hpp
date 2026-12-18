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
    std::string name;                       // "Motherboard Lighting Service"
    std::string vendor;                     // "MSI"
    std::vector<std::string> processes;     // exe naam, ".exe" ke baghair
    std::vector<std::string> services;      // Windows service naam
    std::vector<std::string> deviceHints;   // kin categories se taluq ho sakta hai
    // RGB chalata hai ya nahi. System Telemetry Utility / frame-overlay jaisi companion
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
// Sirf ye jaanchna ho ke naam catalogue mein hai ya nahi
// (process enumeration filter ke liye): app ka pointer
// nahi chahiye to yehi halka raasta hai.
bool isVendorProcessName(const std::string& processOrService);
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
    CompanionAppNotConflict, // telemetry utility/frame-overlay jaisi non-RGB app — kabhi conflict nahi
    ConflictReadOnly,        // saboot ke saath conflict — device read-only
    UnknownOwnershipReadOnly // ownership pata nahi — ehtiyaatan read-only
};
// Process/service companion (non-RGB) app hai ya nahi, masalan
// TelemetryUtility.exe / frame-overlay.exe. Aisi app ke saath app saath-saath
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
    // Probe mukammal hua ya nahi (process scan + identity probe dono
    // asal mein chal kar khatam hue). Adhoora/fail probe kabhi
    // verified-free ka saboot nahi banta: evidence UnknownOwnership
    // rahega aur write nahi jayega. Sirf exclusive-access /
    // backend vendor-owned saboot is se bhaari hai, kyunki woh khud
    // conflict ka pakka saboot hai. Default true purane callers ke
    // liye hai jo mukammal facts dete hain; platform layer hamesha
    // asal halat likhegi.
    bool probeComplete = true;
};
OwnershipEvidence evidenceFromFacts(const OwnershipProbeFacts& facts);

// --- Platform wiring ke pure hisse (unit-testable, koi OS call nahi) ---
// Platform layer (Win32 app) chal rahe process naamon ki list deti hai;
// pehchan aur facts banana yahan hota hai taake shipped app aur tests
// ek hi logic istemal karein. Process naam sirf parhe jate hain —
// vendor app ko terminate/disable karne ka koi raasta yahan bhi nahi.
struct VendorProcessMatch {
    std::string application;  // catalogue naam, masalan "Motherboard Lighting Service"
    std::string process;      // jaisa naam mila, masalan "motherboard-lighting.exe"
    bool controlsRgb = true;  // false = companion (telemetry utility/frame-overlay)
    bool serviceName = false; // naam catalogue ki service list se mila
};
// Har chal rahe process ko catalogue se milao (case-insensitive,
// ".exe" ignore). Na mile to koi match nahi — andaza kabhi nahi.
std::vector<VendorProcessMatch> matchVendorProcesses(
    const std::vector<std::string>& processNames);

// HID open fail honay par backend error text se exclusive-access ka
// saboot: sirf Win32 ERROR_SHARING_VIOLATION (32) ya
// ERROR_ACCESS_DENIED (5) asal exclusive-access hai. Baaki har open
// fail (device gaya, driver masla, ...) unknown ownership hai,
// conflict ka jhoota dawa nahi.
bool isExclusiveAccessErrorText(const std::string& errorText);

// Platform layer ke kacche inputs; assessOwnershipProbe in se sachhe
// OwnershipProbeFacts banata hai.
struct OwnershipProbeInputs {
    bool processScanComplete = false;  // process enumeration mukammal hui
    std::vector<std::string> runningProcesses;
    bool exclusiveAccessError = false; // HID open par exclusive saboot
    bool identityProbeResponded = false;
    // Poora probe mukammal: process scan bhi aur identity probe bhi
    // asal mein khatam hua (ya exclusive saboot mila). Platform layer
    // ye sach likhegi; adhoora probe = UnknownOwnership.
    bool probeComplete = false;
};
struct OwnershipProbeAssessment {
    OwnershipProbeFacts facts;
    std::vector<VendorProcessMatch> matches;
    // Pehla RGB-control karne wala vendor app jo chal raha hai
    // (companion kabhi nahi); koi na ho to khaali.
    std::string primaryApplication;
    std::string primaryProcess;
    OwnershipEvidence evidence = OwnershipEvidence::UnknownOwnership;
};
OwnershipProbeAssessment assessOwnershipProbe(
    const OwnershipProbeInputs& inputs);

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
