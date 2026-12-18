using System.Text.Json;

namespace NrgbWinUI.Models;

/// <summary>
/// Why an engine operation did not fully succeed. These kinds are
/// kept distinct end to end (service, result, UI text) so a timeout
/// is never shown as a device problem, a partial apply is never
/// shown as success, and an unsupported effect is never shown as a
/// crash. Every kind has a plain-text label: status is never
/// communicated by colour alone.
/// </summary>
public enum EngineErrorKind
{
    None,
    Timeout,
    Crash,
    DeviceUnavailable,
    Unsupported,
    Partial,
    MalformedResponse,
    OversizedResponse,
    Conflict,
    Cancelled,
    Shutdown,
    Unknown
}

/// <summary>UI-facing engine state, always paired with a text label.</summary>
public enum EngineState
{
    NotStarted,
    Starting,
    Ready,
    Busy,
    Degraded,
    Restarting,
    Unavailable,
    ShuttingDown,
    Stopped
}

public static class EngineHealthText
{
    public static string Label(EngineState state) => state switch
    {
        EngineState.NotStarted => "Engine not started",
        EngineState.Starting => "Engine starting",
        EngineState.Ready => "Engine ready",
        EngineState.Busy => "Engine busy",
        EngineState.Degraded => "Engine needs a fresh detect",
        EngineState.Restarting => "Engine restarting",
        EngineState.Unavailable => "Engine unavailable",
        EngineState.ShuttingDown => "Engine shutting down",
        EngineState.Stopped => "Engine stopped",
        _ => "Engine state unknown"
    };

    public static string Label(EngineErrorKind kind) => kind switch
    {
        EngineErrorKind.None => "No error",
        EngineErrorKind.Timeout => "Engine timed out; the result is uncertain and was not repeated",
        EngineErrorKind.Crash => "Engine stopped unexpectedly; nothing was repeated",
        EngineErrorKind.DeviceUnavailable => "Device unavailable or not detected",
        EngineErrorKind.Unsupported => "Not supported on this hardware; nothing was sent",
        EngineErrorKind.Partial => "Partially applied; only the confirmed channels changed",
        EngineErrorKind.MalformedResponse => "Engine reply was malformed and was rejected",
        EngineErrorKind.OversizedResponse => "Engine reply was oversized and was rejected whole",
        EngineErrorKind.Conflict => "Another lighting program may be in control; writes are paused",
        EngineErrorKind.Cancelled => "Cancelled; an uncertain write was not repeated",
        EngineErrorKind.Shutdown => "App is shutting down; nothing was sent",
        _ => "Engine error"
    };
}

/// <summary>Typed engine failure carrying its kind, never a bare string.</summary>
public sealed class EngineProtocolException : Exception
{
    public EngineErrorKind Kind { get; }

    public EngineProtocolException(EngineErrorKind kind, string message)
        : base(message) => Kind = kind;
}

/// <summary>
/// Bounded restart policy for the engine *process start* only.
/// A failed or uncertain hardware write is never retried by this
/// policy (or anywhere): restart may bring back a channel for a
/// fresh detect, it never re-sends a command. Attempts are capped
/// with deterministic backoff, so a crashing engine can never spin
/// in an infinite restart loop; after the cap the engine stays
/// Unavailable until the user explicitly detects again.
/// </summary>
public static class EngineRestartPolicy
{
    public const int MaxStartAttempts = 3;

    /// <summary>Deterministic backoff before attempt N (1-based retry).</summary>
    public static TimeSpan BackoffForRetry(int retry) => retry switch
    {
        <= 0 => TimeSpan.Zero,
        1 => TimeSpan.FromMilliseconds(250),
        2 => TimeSpan.FromMilliseconds(500),
        _ => TimeSpan.FromMilliseconds(1000)
    };

    public static bool MayStartAgain(int attemptsSoFar) =>
        attemptsSoFar < MaxStartAttempts;

    /// <summary>Only process start / read-only detect may be re-attempted.</summary>
    public static bool MayRepeat(EngineErrorKind kind, bool wasWrite) =>
        !wasWrite && kind is EngineErrorKind.Crash or EngineErrorKind.Timeout;
}

/// <summary>
/// Validation of one engine reply frame before any field is trusted.
/// Malformed, incomplete or wrongly-typed replies are rejected
/// whole; nothing is repaired into a plausible-looking success.
/// Unknown extra fields are ignored (forward-compatible), but a
/// known field with the wrong type rejects the frame, because the
/// stream can no longer be trusted to mean what it appears to mean.
/// </summary>
public static class EngineResponseValidation
{
    private static readonly string[] BooleanFields =
        { "ok", "controllerPresent", "safeMode", "halted", "backendUnavailable" };
    private static readonly string[] StringArrayFields =
    {
        "controllableChannels", "effects", "appliedChannels",
        "skippedChannels", "restoredChannels", "profiles", "applied"
    };
    private static readonly string[] ObjectArrayFields =
        { "headers", "drivers", "ram", "peripherals", "gpus" };

    public static void Validate(JsonElement reply)
    {
        if (reply.ValueKind != JsonValueKind.Object)
            throw new EngineProtocolException(
                EngineErrorKind.MalformedResponse,
                "Neuro Engine reply was not a JSON object and was rejected.");
        // Duplicate top-level keys make a frame ambiguous (which
        // value did the sender mean?): reject whole. The wire
        // protocol has no checksum field; integrity here is
        // frame bounds + strict shape + exact identity gates,
        // and no checksum is invented.
        var seen = new HashSet<string>(StringComparer.Ordinal);
        foreach (var property in reply.EnumerateObject())
            if (!seen.Add(property.Name))
                throw Malformed(property.Name);
        foreach (var field in BooleanFields)
            if (reply.TryGetProperty(field, out var v) &&
                v.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
                throw Malformed(field);
        foreach (var field in StringArrayFields)
        {
            if (!reply.TryGetProperty(field, out var v)) continue;
            if (v.ValueKind != JsonValueKind.Array) throw Malformed(field);
            foreach (var item in v.EnumerateArray())
                if (item.ValueKind != JsonValueKind.String)
                    throw Malformed(field);
            // A channel list is bounded by the hardware reality it
            // describes; an absurd list is a desynced/hostile frame.
            if (v.GetArrayLength() > 512) throw Malformed(field);
        }
        foreach (var field in ObjectArrayFields)
        {
            if (!reply.TryGetProperty(field, out var v)) continue;
            if (v.ValueKind != JsonValueKind.Array) throw Malformed(field);
            foreach (var item in v.EnumerateArray())
                if (item.ValueKind != JsonValueKind.Object)
                    throw Malformed(field);
            if (v.GetArrayLength() > 1024) throw Malformed(field);
        }
        foreach (var field in new[]
                 { "error", "statusMessage", "message", "version",
                   "firmware" })
            if (reply.TryGetProperty(field, out var v) &&
                (v.ValueKind is not (JsonValueKind.String or
                    JsonValueKind.Null) ||
                 (v.ValueKind == JsonValueKind.String &&
                  (v.GetString()?.Length ?? 0) > 8192)))
                throw Malformed(field);
    }

    private static EngineProtocolException Malformed(string field) => new(
        EngineErrorKind.MalformedResponse,
        $"Neuro Engine reply field '{field}' had an unexpected shape " +
        "and the reply was rejected whole.");
}
