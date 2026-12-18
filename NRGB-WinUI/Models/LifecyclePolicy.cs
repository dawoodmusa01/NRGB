namespace NrgbWinUI.Models;

/// <summary>System/device lifecycle events the app must survive honestly.</summary>
public enum LifecycleEvent
{
    Suspend,
    Resume,
    Hibernate,
    Shutdown,
    SignOut,
    FastStartup,
    DeviceRemoved,
    DeviceArrived,
    DeviceRemovalDuringApply,
    DpiChanged,
    CloseWhileBusy
}

/// <summary>
/// What one lifecycle event requires. Confirmed hardware state and
/// saved state are separate: events may invalidate confirmed truth
/// and capabilities, they never delete saved settings/profiles and
/// never trigger an automatic re-apply of an unverified look.
/// </summary>
public sealed record LifecycleDecision(
    bool BlockWrites,
    bool RequireRedetect,
    bool ClearConfirmed,
    bool RefreshCapabilities,
    bool PreserveSaved,
    bool NeverAutoReapply,
    bool UncertainWrite,
    string TextLabel);

public static class LifecyclePolicy
{
    public static LifecycleDecision Decide(LifecycleEvent evt, bool busy)
    {
        switch (evt)
        {
            case LifecycleEvent.Suspend:
            case LifecycleEvent.Hibernate:
                // Optional sleep-off runs first (SettingsStore);
                // after that writes block until resume + redetect.
                return new(true, true, false, true, true, true, busy,
                    "System suspending; lighting writes are paused");
            case LifecycleEvent.Resume:
            case LifecycleEvent.FastStartup:
                // Hardware may have reset while away. Confirmed
                // state is last-known only until a fresh detect;
                // the saved look is preserved, never auto-reapplied
                // beyond the existing explicit restore-on-boot rule.
                return new(true, true, true, true, true, true, false,
                    "System resumed; checking the controller again before any write");
            case LifecycleEvent.Shutdown:
            case LifecycleEvent.SignOut:
                return new(true, false, false, false, true, true, busy,
                    "System shutting down; no lighting command is sent");
            case LifecycleEvent.DeviceRemoved:
                // A disconnected device is never assumed controllable.
                return new(true, true, true, true, true, true, false,
                    "Device disconnected; it is not controllable until detected again");
            case LifecycleEvent.DeviceRemovalDuringApply:
                // The write may or may not have landed: uncertain,
                // never repeated, confirmed truth cleared.
                return new(true, true, true, true, true, true, true,
                    "Device disconnected during apply; the result is uncertain and was not repeated");
            case LifecycleEvent.DeviceArrived:
                return new(true, true, true, true, true, true, false,
                    "Device connected; detecting it before any write");
            case LifecycleEvent.DpiChanged:
                // Display-only: no hardware state changes, no redetect.
                return new(false, false, false, false, true, true, false,
                    "Display scaling changed; lighting state is unchanged");
            case LifecycleEvent.CloseWhileBusy:
                // Refuse new writes, await the in-flight answer with
                // a bounded wait, then close the channel. An answer
                // that never arrives stays uncertain, never repeated.
                return new(true, true, false, false, true, true, busy,
                    "Closing while busy; no new command is sent and nothing is repeated");
            default:
                return new(true, true, true, true, true, true, busy,
                    "Lifecycle change; checking the controller again");
        }
    }
}

/// <summary>
/// Accessibility contracts that live in code (the visual tree is
/// frozen): status always has text, motion follows the system
/// setting, and focus order is a declared logical order for any
/// future visual pass to honour.
/// </summary>
public static class AccessibilityContract
{
    /// <summary>Reduced motion: animation only when the system allows it.</summary>
    public static bool AnimationAllowed(bool systemAnimationsEnabled) =>
        systemAnimationsEnabled;

    /// <summary>Logical focus order; visible focus is a style concern.</summary>
    public static readonly string[] FocusOrder =
    {
        "navigation", "device-zones", "effect", "colour",
        "brightness", "speed", "apply", "status"
    };

    /// <summary>An error is announced as text, never colour alone.</summary>
    public static string ErrorAnnouncement(EngineErrorKind kind, string? detail) =>
        string.IsNullOrWhiteSpace(detail)
            ? EngineHealthText.Label(kind)
            : $"{EngineHealthText.Label(kind)}. {detail}";
}
