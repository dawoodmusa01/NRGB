#pragma once
#include "urgb/config.hpp"
#include "urgb/device_state.hpp"
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace urgb {

// Stage 7 — Profiles.
//
// Existing Profile/ProfileManager (config.hpp) hi asal storage hai; ye
// module us ke upar profile management deta hai: create / rename /
// duplicate / delete / import / export / default, atomic write
// (temp + rename, atomicWriteFile se), .bak backup, corrupt file par
// backup se recovery, sakht validation, shutdown save plan aur restart
// restore plan.
//
// Restart ka lazmi order: detect -> profile load + validation ->
// selection restore -> ownership check -> apply. Apply sirf tab jab
// profile validation pass ho, device asal mein laga ho, selectable ho
// (RAM / DETECTED ONLY / UNSUPPORTED / UNKNOWN kabhi nahi) aur ownership
// verified free ho (vendor app sirf chal raha hona conflict nahi;
// verified vendor-owned / exclusive-access / unknown ownership par us
// device ke liye apply nahi hota — safe mode wala raasta).
//
// Ye module khud hardware ko haath nahi lagata: apply/select/ownership
// check caller ke callbacks se hote hain (SelectionManager), taake
// unit tests mein mock chal sake aur asal hardware write sirf wahi
// verified raasta le jo pehle se hai.

// Profile naam ki validation. Naam file naam banta hai, is liye path
// separators aur Windows-reserved characters mana hain.
bool validateProfileName(const std::string& name, std::string& error);

// Profile ki sakht validation (ProfileManager::validate se aage):
// naam, schema, device ids, effect catalogue mein ho, brightness/speed
// range mein hon (clamp nahi, reject), direction maloom ho.
bool validateProfileStrict(const Profile& profile, std::string& error);

struct ProfileInfo {
    std::string name;
    bool isDefault = false;
    bool isActive = false;
    int deviceCount = 0;
    int selectedCount = 0;
    bool recoveredFromBackup = false;  // main file corrupt thi, .bak se parha
};

class ProfileStore {
public:
    explicit ProfileStore(std::filesystem::path directory);

    const std::filesystem::path& directory() const { return directory_; }
    bool exists(const std::string& name) const;

    // Saaray profiles (naam ke hisaab se sorted). Corrupt profile skip
    // hota hai aur warnings mein wajah aati hai; .bak se recover honay
    // wala profile list mein recoveredFromBackup=true ke saath aata hai.
    bool list(std::vector<ProfileInfo>& out, std::vector<std::string>& warnings,
              const std::string& activeProfile = "") const;

    // Naya khaali profile. Pehle se maujood ho to fail (overwrite nahi).
    bool create(const std::string& name, std::string& error);
    // Diye gaye profile ko naye naam se save karo (create, overwrite nahi).
    bool createFrom(const std::string& name, const Profile& profile, std::string& error);
    // Maujooda profile save karo (atomic write + .bak backup).
    bool save(const Profile& profile, std::string& error);
    bool load(const std::string& name, Profile& out, std::string& error,
              bool& recovered) const;

    bool rename(const std::string& oldName, const std::string& newName,
                std::string& error);
    bool duplicate(const std::string& source, const std::string& newName,
                   std::string& error);
    // Default profile delete nahi hota; pehle kisi aur ko default banao.
    bool remove(const std::string& name, std::string& error);

    // Import: bahar ki JSON file parho, validate karo, phir save karo.
    // Naam profile ke andar wala hi rehta hai. overwrite=false par
    // maujooda naam se takrao fail hai.
    bool importProfile(const std::filesystem::path& sourceFile, bool overwrite,
                       std::string& importedName, std::string& error);
    // Export: profile ko diye gaye path par atomic write se likho.
    bool exportProfile(const std::string& name,
                       const std::filesystem::path& destinationFile,
                       std::string& error) const;

    // Default profile: marker file mein naam rehta hai (atomic write).
    bool setDefault(const std::string& name, std::string& error);
    // Marker na ho / profile ghayab ho to "Default" agar maujood hai,
    // warna khaali string.
    std::string defaultProfile() const;
    // Default profile maujood na ho to khaali "Default" bana kar default
    // set kar do (pehli dafa app chalne par).
    bool ensureDefault(std::string& error);

    // Explicit backup: maujooda profile file ki copy .bak mein.
    bool backup(const std::string& name, std::string& error) const;
    // Corrupt main file ko .bak ke content se theek karo (atomic write).
    // Main file theek ho to kuch nahi hota, repaired=false.
    bool repairFromBackup(const std::string& name, bool& repaired,
                          std::string& error) const;

private:
    std::filesystem::path fileFor(const std::string& name) const;
    std::filesystem::path defaultMarkerFile() const;
    std::filesystem::path directory_;
    mutable ProfileManager manager_;
};

// --- Shutdown save plan -------------------------------------------------
// App band honay par order: queued writes cancel -> active profile save
// (atomic) -> app config save (atomic) -> ownership release/restore
// (caller) -> log flush. Plan pehle banta hai taake UI/test order dekh
// sakay; execute sirf file writes khud karta hai, baaki callbacks se.
enum class ShutdownStep {
    CancelQueuedWrites,
    SaveActiveProfile,
    SaveAppConfig,
    ReleaseOwnership,
    FlushLog
};
const char* toString(ShutdownStep step);

struct ShutdownSavePlan {
    std::vector<ShutdownStep> steps;
    std::string activeProfile;
    bool profileDirty = false;
};

ShutdownSavePlan makeShutdownSavePlan(const std::string& activeProfile,
                                      bool profileDirty);

struct ShutdownCallbacks {
    std::function<void()> cancelQueuedWrites;
    std::function<void()> releaseOwnership;
    std::function<void()> flushLog;
};

struct ShutdownReport {
    std::vector<std::string> done;    // mukammal steps ke naam
    std::vector<std::string> errors;  // "step: wajah" (best effort, rukta nahi)
    bool ok() const { return errors.empty(); }
};

// profile/config nullptr hon to woh save step skip hota hai (plan mein
// step rehta hai lekin report mein nahi aata). Ek step fail ho to baaki
// phir bhi chalte hain; errors report mein aate hain.
ShutdownReport executeShutdownSave(const ShutdownSavePlan& plan,
                                   ProfileStore& store, const Profile* profile,
                                   ConfigManager* configManager,
                                   const AppConfig* config,
                                   const ShutdownCallbacks& callbacks);

// --- Restart restore plan ----------------------------------------------
// Detection ka snapshot (hardware se alag, test mein haath se banta hai).
struct DetectedDeviceSnapshot {
    std::string deviceId;
    std::string category;    // motherboard, ram, keyboard, mouse...
    std::string connection;  // usb-hid, smbus...
    CompatibilityStatus status = CompatibilityStatus::UnknownHardware;
    bool present = false;
    OwnershipEvidence ownership = OwnershipEvidence::UnknownOwnership;
};

enum class RestoreAction {
    Apply,               // select + ownership check + apply
    SkipNotSelected,     // profile mein tick nahi tha
    SkipNotPresent,      // selected tha lekin laga nahi (pending)
    SkipNotSelectable,   // RAM / DETECTED ONLY / UNSUPPORTED / UNKNOWN
    SkipOwnership        // vendor-owned / exclusive / unknown ownership
};
const char* toString(RestoreAction action);

struct DeviceRestoreDecision {
    std::string deviceId;
    std::string category;
    RestoreAction action = RestoreAction::SkipNotSelected;
    std::string reason;
    EffectSettings settings;  // profile wali settings (Apply par istemal)
};

enum class RestoreStep {
    Detect,
    LoadProfile,
    ValidateProfile,
    RestoreSelection,
    OwnershipCheck,
    Apply
};
const char* toString(RestoreStep step);

struct RestartRestorePlan {
    std::vector<RestoreStep> steps;  // hamesha yehi order
    std::string profileName;
    bool autoLoadEnabled = true;
    bool profileValid = false;
    std::string validationError;
    std::vector<DeviceRestoreDecision> decisions;
    // Apply tabhi jab auto-load on ho AUR profile validation pass ho.
    bool mayApply() const { return autoLoadEnabled && profileValid; }
    int applyCount() const;
};

// Plan banana khud koi hardware kaam nahi karta. Profile invalid ho to
// har decision Skip rehta hai aur mayApply() false hota hai.
RestartRestorePlan buildRestartRestorePlan(
    const Profile& profile, const std::vector<DetectedDeviceSnapshot>& detected,
    bool autoLoadEnabled);

struct RestoreCallbacks {
    // Apply se theek pehle dobara ownership check (plan purana ho sakta
    // hai). VerifiedFree / VendorAppRunningOnly ke ilawa sab par skip.
    std::function<OwnershipEvidence(const std::string& deviceId)> ownershipCheck;
    std::function<bool(const std::string& deviceId, std::string& error)> select;
    std::function<bool(const std::string& deviceId, const EffectSettings& settings,
                       std::string& error)>
        apply;
    // Apply fail ho to select ki hui ownership wapas chhodne ke liye.
    std::function<void(const std::string& deviceId)> deselect;
};

struct RestoreReport {
    std::vector<std::string> applied;
    std::vector<std::string> skipped;  // "id: wajah"
    std::vector<std::string> errors;   // "id: wajah"
};

// Order ki pabandi code mein hai: validation pass na ho to ek bhi
// callback nahi chalta; har device par ownership check select/apply se
// pehle hota hai.
RestoreReport executeRestartRestore(const RestartRestorePlan& plan,
                                    const RestoreCallbacks& callbacks);

} // namespace urgb
