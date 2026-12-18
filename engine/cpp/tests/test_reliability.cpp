// Reliability helpers (2026-12-14): power state machine,
// auto-profile debounce, keyboard focus, UI strings.
// Software proof only; no hardware is touched.
#include "urgb/reliability.hpp"

#include <cstdio>
#include <string>

using namespace urgb;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

int main() {
    // --- Power: suspend pauses streaming, never turns off by
    // default, resume re-probes and re-applies. ---
    {
        PowerStateMachine power;
        PowerAction a = power.onEvent(PowerEvent::Suspend, true, true);
        CHECK(a.pauseStreaming, "suspend pauses streaming");
        CHECK(!a.turnOff, "suspend does not turn off by default");
        CHECK(power.suspended(), "suspended state recorded");
        PowerAction dup = power.onEvent(PowerEvent::Suspend, true, true);
        CHECK(!dup.pauseStreaming && !dup.turnOff,
              "duplicate suspend is a no-op");
        PowerAction r = power.onEvent(PowerEvent::Resume, false, false);
        CHECK(r.reprobe, "resume re-probes stale handles");
        CHECK(r.reapply, "resume re-applies the active look");
        CHECK(!power.suspended(), "resume clears suspended state");
    }
    // Opt-in sleep-off, and idle suspend/resume stays quiet.
    {
        PowerStateMachine power(true);
        PowerAction a = power.onEvent(PowerEvent::Suspend, false, true);
        CHECK(a.turnOff, "opt-in sleep setting turns lights off");
        CHECK(!a.pauseStreaming, "no streaming, nothing to pause");
        PowerStateMachine idle;
        idle.onEvent(PowerEvent::Suspend, false, false);
        PowerAction r = idle.onEvent(PowerEvent::Resume, false, false);
        CHECK(r.reprobe && !r.reapply,
              "idle resume re-probes but sends nothing");
        PowerAction orphan =
            PowerStateMachine().onEvent(PowerEvent::Resume, false, false);
        CHECK(orphan.reprobe && !orphan.reapply,
              "resume without suspend still re-probes");
        PowerAction down =
            PowerStateMachine().onEvent(PowerEvent::Shutdown, true, true);
        CHECK(down.pauseStreaming && !down.turnOff,
              "shutdown pauses streaming, lights untouched");
    }

    // --- Auto-profile: off by default, debounce, case/path
    // insensitive, no repeat requests. ---
    {
        AutoProfileSwitcher sw;
        sw.configure(false, {{"game.exe", "Gaming"}});
        CHECK(!sw.poll(0, "game.exe"), "disabled switcher stays quiet");
        CHECK(!sw.poll(10000, "game.exe"), "disabled stays quiet later");

        sw.configure(true, {{"Game.EXE", "Gaming"},
                            {"vlc.exe", "Movie"}},
                     1500);
        CHECK(!sw.poll(0, "game.exe"), "first sighting only arms");
        CHECK(!sw.poll(1000, "game.exe"), "debounce window holds");
        auto hit = sw.poll(1600, "C:\\Games\\GAME.exe");
        CHECK(hit && *hit == "Gaming",
              "stable foreground app switches profile");
        CHECK(!sw.poll(5000, "game.exe"), "no repeat switch request");
        CHECK(!sw.poll(6000, "notepad.exe"), "unmapped app ignored");
        CHECK(!sw.poll(7000, "vlc.exe"), "new candidate re-arms");
        auto movie = sw.poll(9000, "vlc.exe");
        CHECK(movie && *movie == "Movie", "second mapping switches");
        CHECK(AutoProfileSwitcher::normalizeProcessName(
                  "C:\\a\\B.Exe") == "b.exe",
              "process name normalized");
    }

    // --- Keyboard focus ring + percent adjust. ---
    CHECK(nextFocusIndex(-1, 1, 6) == 0, "Tab enters at first stop");
    CHECK(nextFocusIndex(-1, -1, 6) == 5, "Shift+Tab enters at last");
    CHECK(nextFocusIndex(5, 1, 6) == 0, "Tab wraps forward");
    CHECK(nextFocusIndex(0, -1, 6) == 5, "Shift+Tab wraps back");
    CHECK(nextFocusIndex(0, 1, 0) == -1, "no stops, no focus");
    CHECK(adjustPercent(98, 5) == 100, "percent clamps high");
    CHECK(adjustPercent(2, -5) == 0, "percent clamps low");

    // --- UI strings: English source, locale fallback. ---
    CHECK(std::string(uiString(UiString::AppName)) == "N/RGB",
          "app name string");
    CHECK(std::string(uiString(UiString::SleepResumed, "ur")).size() > 0,
          "unknown locale falls back to English");
    CHECK(std::string(uiString(UiString::TickDeviceFirst)) != "",
          "labels never empty");

    std::printf("reliability: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
