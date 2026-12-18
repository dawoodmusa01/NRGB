#pragma once
#include <algorithm>

namespace urgb {

// Game-friendly policy (Dawood ki hidayat: kisi game ke saath conflict
// na ho).
//
// Usool, jo code mein bandhe hue hain aur setting se khul nahi sakte:
// - N/RGB kabhi overlay nahi banati, kisi process mein injection ya
//   hook nahi karti, game ki memory nahi parhti — anti-cheat ko
//   trigger karne wali koi harkat is app mein hai hi nahi. Ye flags
//   hamesha false hain; inhein on karne ka koi raasta nahi.
// - Fullscreen game chalte waqt software animation sust ho jati hai
//   (FPS cap gir jata hai) aur detection polling sust ho jati hai,
//   taake CPU/RAM game ke liye khaali rahe. Hardware-side effect
//   chalta rehta hai kyunki woh device khud chalata hai, CPU nahi
//   khata — is liye rang game ke dauran bhi rehta hai.
// - Window chhupa (tray) ho to animation timer band, polling sust:
//   background mein app taqreeban soyi rehti hai.
//
// Ye sirf policy ka faisla hai; asal timer platform/UI layer lagati
// hai. Koi RAM/CPU target claim nahi — naapa gaya number hi sach hai.

inline constexpr int kGameAnimationFpsCap = 10;    // game mein zyada se zyada
inline constexpr int kGamePollingIntervalMs = 10000; // game mein polling sust
inline constexpr int kIdlePollingIntervalMs = 10000; // tray/background mein sust
inline constexpr int kMinPollingIntervalMsGuard = 500; // is se tez polling kabhi nahi

struct GameGuardInput {
    bool fullscreenGameRunning = false; // platform layer batati hai
    bool windowVisible = true;
    bool animationActive = false;       // software-frame effect chal raha hai
    bool hardwareEffectActive = false;  // device-side effect (CPU nahi khata)
    int requestedFpsCap = 30;
    int requestedPollingMs = 2000;
};

struct GameGuardPolicy {
    int animationFpsCap = 0;        // 0 = animation timer band
    int pollingIntervalMs = kIdlePollingIntervalMs;
    bool hardwareEffectMayContinue = true;
    // Bandhe hue usool — hamesha false, setting se nahi khulte.
    bool overlayAllowed = false;
    bool injectionAllowed = false;
    bool hookAllowed = false;
    bool readGameMemoryAllowed = false;
};

inline GameGuardPolicy gameGuardPolicy(const GameGuardInput& in) {
    GameGuardPolicy policy;
    // Polling kabhi hadd se tez nahi, chahe setting kuch bhi kahe.
    int polling = std::max(in.requestedPollingMs, kMinPollingIntervalMsGuard);
    if (in.fullscreenGameRunning)
        polling = std::max(polling, kGamePollingIntervalMs);
    if (!in.windowVisible)
        polling = std::max(polling, kIdlePollingIntervalMs);
    policy.pollingIntervalMs = polling;

    if (!in.animationActive || !in.windowVisible) {
        // Software frame ki zaroorat hi nahi: timer band, CPU khaali.
        // Hardware effect phir bhi chalta rehta hai.
        policy.animationFpsCap = 0;
    } else {
        int cap = std::clamp(in.requestedFpsCap, 1, 60);
        if (in.fullscreenGameRunning)
            cap = std::min(cap, kGameAnimationFpsCap);
        policy.animationFpsCap = cap;
    }
    policy.hardwareEffectMayContinue = true;
    return policy;
}

// Ek software frame ka waqt budget (ms): cap se zyada tez frame kabhi
// nahi, taake game ke frame time mein dakhal na ho.
inline int gameGuardFrameBudgetMs(const GameGuardPolicy& policy) {
    if (policy.animationFpsCap <= 0) return 0;  // timer band
    return (1000 + policy.animationFpsCap - 1) / policy.animationFpsCap;
}

} // namespace urgb
