using System.Text.Json;
using System.Text.Json.Nodes;
using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Typed wrapper over the real Neuro Engine commands. Success is only
/// ever what the engine confirmed in appliedChannels; ok:true alone is
/// never treated as success.
/// </summary>
public sealed class NeuroEngineService : IAsyncDisposable
{
    private NeuroEngineClient? _client;
    /// <summary>Last engine detect report; every write is gated
    /// against it in this layer, whatever the caller believed.</summary>
    private DetectResult? _lastDetect;

    /// <summary>
    /// Set after any connection failure, timeout, halt or conflict
    /// during a write. While set, every further write is refused
    /// until a fresh detect succeeds: a failed hardware operation
    /// is never automatically repeated, and reconnecting never
    /// re-applies anything by itself.
    /// </summary>
    private bool _needsRedetect;
    private bool _sessionDead;

    private bool _shuttingDown;

    public bool NeedsRedetect => _needsRedetect;
    private readonly SemaphoreSlim _startGate = new(1, 1);

    /// <summary>UI-facing engine state, always with a text label.</summary>
    public EngineState State { get; private set; } = EngineState.NotStarted;
    public EngineErrorKind LastErrorKind { get; private set; } =
        EngineErrorKind.None;
    public string StateText => EngineHealthText.Label(State);
    public string LastErrorText => EngineHealthText.Label(LastErrorKind);

    private void SetState(EngineState state, EngineErrorKind kind)
    {
        State = state;
        LastErrorKind = kind;
        DiagnosticsLog.Write(
            kind == EngineErrorKind.None ? LogSeverity.Info
                : LogSeverity.Warning,
            "engine", $"{StateText}; {LastErrorText}");
    }

    private static EngineErrorKind Classify(Exception ex) => ex switch
    {
        EngineProtocolException protocol => protocol.Kind,
        TimeoutException => EngineErrorKind.Timeout,
        OperationCanceledException => EngineErrorKind.Cancelled,
        _ => EngineErrorKind.Crash
    };

    public static string EnginePath =>
        Path.Combine(AppContext.BaseDirectory, "neuro-engine.exe");

    private async Task<NeuroEngineClient?> EnsureStartedAsync()
    {
        // After shutdown the engine is never restarted: a late
        // detect/diagnostic must not resurrect an orphan process
        // behind a closing window.
        if (_shuttingDown) return null;
        if (_client?.IsRunning == true) return _client;
        await _startGate.WaitAsync();
        try
        {
            if (_shuttingDown) return null;
            if (_client?.IsRunning == true) return _client;
            if (_client is not null) await _client.DisposeAsync();
            _client = null;
            if (!File.Exists(EnginePath))
            {
                SetState(EngineState.Unavailable,
                    EngineErrorKind.DeviceUnavailable);
                return null;
            }
            // Controlled restart: bounded attempts with backoff,
            // process start only. No command is ever re-sent here,
            // so a crashing engine cannot loop forever and an
            // uncertain write can never be repeated by restarting.
            for (var attempt = 1;
                 EngineRestartPolicy.MayStartAgain(attempt - 1);
                 attempt++)
            {
                if (attempt > 1)
                {
                    SetState(EngineState.Restarting, LastErrorKind);
                    await Task.Delay(
                        EngineRestartPolicy.BackoffForRetry(attempt - 1));
                }
                try
                {
                    _client = new NeuroEngineClient(EnginePath);
                    if (_client.IsRunning)
                    {
                        SetState(EngineState.Ready, EngineErrorKind.None);
                        return _client;
                    }
                    await _client.DisposeAsync();
                    _client = null;
                }
                catch
                {
                    _client = null;
                }
            }
            SetState(EngineState.Unavailable, EngineErrorKind.Crash);
            return null;
        }
        finally
        {
            _startGate.Release();
        }
    }

    private async Task<JsonElement?> CallAsync(JsonObject command,
        bool isDetect = false, int timeoutMs = 20000)
    {
        // Only a fresh detect may (re)start the engine after a
        // failure. Any other command on a dead/new session would
        // be gated on a stale detect from the old session.
        if (_sessionDead && !isDetect)
            throw new EngineProtocolException(
                EngineErrorKind.DeviceUnavailable,
                "Lighting writes are paused until a fresh detect succeeds.");
        var client = await EnsureStartedAsync();
        if (client is null) return null;
        try
        {
            return await client.SendAsync(command, timeoutMs);
        }
        catch (Exception ex)
        {
            // Central failure latch: reads/diagnostics included.
            // A killed/timed-out engine invalidates the old detect
            // for every later write until DetectAsync succeeds.
            _needsRedetect = true;
            _sessionDead = true;
            if (!_shuttingDown)
                SetState(EngineState.Unavailable, Classify(ex));
            throw;
        }
    }

    private static JsonArray Strings(IEnumerable<string> values) =>
        new(values
            .Select(value => (JsonNode?)JsonValue.Create(value))
            .ToArray());

    // ---------- detect ----------

    public async Task<DetectResult> DetectAsync()
    {
        try
        {
            var r = await CallAsync(
                new JsonObject { ["cmd"] = "detect" },
                isDetect: true);
            if (r is null)
            {
                _lastDetect = Unavailable(
                    "neuro-engine.exe was not found beside the app.");
                return _lastDetect;
            }
            _lastDetect = ParseDetect(r.Value);
            // A successful fresh detect is the only way back from a
            // connection failure or conflict. It re-applies nothing.
            // A detect the engine itself marked not-ok authorises
            // nothing and keeps writes paused.
            _sessionDead = false;
            if (_lastDetect.Ok && !_lastDetect.SafeMode &&
                _lastDetect.ControllerPresent &&
                !_lastDetect.BackendUnavailable)
                _needsRedetect = false;
            else
                _needsRedetect = true;
            if (_lastDetect.SafeMode)
            {
                _lastDetect.ErrorKind = EngineErrorKind.Conflict;
                SetState(EngineState.Degraded, EngineErrorKind.Conflict);
            }
            else if (!_lastDetect.ControllerPresent)
            {
                _lastDetect.ErrorKind = EngineErrorKind.DeviceUnavailable;
                SetState(EngineState.Degraded,
                    EngineErrorKind.DeviceUnavailable);
            }
            else if (_lastDetect.Ok)
            {
                SetState(EngineState.Ready, EngineErrorKind.None);
            }
            return _lastDetect;
        }
        catch (Exception ex)
        {
            _needsRedetect = true;
            _lastDetect = Unavailable(ex.Message);
            _lastDetect.ErrorKind = Classify(ex);
            SetState(EngineState.Unavailable, Classify(ex));
            return _lastDetect;
        }
    }

    private static DetectResult Unavailable(string error) => new()
    {
        Ok = false,
        BackendUnavailable = true,
        ControllerPresent = false,
        Error = error,
        StatusMessage = "The Neuro Engine is unavailable, so lighting controls are disabled."
    };

    private static DetectResult ParseDetect(JsonElement r)
    {
        var result = new DetectResult
        {
            Ok = GetBool(r, "ok"),
            BackendUnavailable = GetBool(r, "backendUnavailable"),
            ControllerPresent = GetBool(r, "controllerPresent"),
            Version = (GetString(r, "version") ?? "").Trim(),
            // Controller firmware, only when the engine reported
            // a non-empty value (it sends "" when the probe did
            // not answer); About shows Detect.Firmware, never an
            // invented or blank value.
            Firmware = string.IsNullOrWhiteSpace(
                    GetString(r, "firmware"))
                ? null
                : GetString(r, "firmware")!.Trim(),
            ControllableChannels = GetStrings(r, "controllableChannels"),
            Effects = GetStrings(r, "effects"),
            StatusMessage = GetString(r, "statusMessage"),
            Error = GetString(r, "error")
        };

        if (r.TryGetProperty("headers", out var headers) && headers.ValueKind == JsonValueKind.Array)
            foreach (var h in headers.EnumerateArray())
                result.Headers.Add(new HeaderInfo
                {
                    Key = GetString(h, "key") ?? "",
                    Label = GetString(h, "label") ?? GetString(h, "key") ?? "",
                    Controllable = GetBool(h, "controllable"),
                    Status = GetString(h, "status") ?? "",
                    ConfiguredLeds = PositiveOrNull(GetInt(h, "configuredLeds")),
                    MaxLeds = PositiveOrNull(GetInt(h, "maxLeds"))
                });

        if (r.TryGetProperty("motherboard", out var mb) && mb.ValueKind == JsonValueKind.Object)
        {
            result.MotherboardModel = GetString(mb, "model");
            result.MotherboardManufacturer = GetString(mb, "manufacturer");
            if (result.MotherboardManufacturer is not null && result.MotherboardManufacturer.Contains("ASUSTeK", StringComparison.OrdinalIgnoreCase)) result.MotherboardManufacturer = "ASUS";
            result.OnboardLeds = GetInt(mb, "onboardLeds") ?? 0;
            result.Rgb12vHeaders = GetInt(mb, "rgb12vHeaders") ?? 0;
            var mbName = string.Join(" ", new[]
                {
                    result.MotherboardManufacturer,
                    result.MotherboardModel
                }.Where(x => !string.IsNullOrWhiteSpace(x))
                 .Select(x => x!.Trim())
                 .Distinct(StringComparer.OrdinalIgnoreCase));
            // Avoid "ASUS ASUS ..." when model already carries brand.
            if (!string.IsNullOrWhiteSpace(result.MotherboardManufacturer) &&
                !string.IsNullOrWhiteSpace(result.MotherboardModel) &&
                result.MotherboardModel.StartsWith(
                    result.MotherboardManufacturer,
                    StringComparison.OrdinalIgnoreCase))
                mbName = result.MotherboardModel.Trim();
            result.MotherboardName =
                string.IsNullOrWhiteSpace(mbName) ? null : mbName;
            // Board identity comes from baseboard data and is shown
            // even when the lighting controller probe did not answer;
            // controller presence stays a separate honest fact.
            if (GetBool(mb, "present") || result.MotherboardName is not null)
                result.Devices.Add(new NamedDevice
                {
                    Name = result.MotherboardName ?? "Motherboard",
                    Detail = GetString(mb, "status") ?? "",
                    Present = true,
                    Category = "motherboard",
                    Status = GetString(mb, "status") ?? ""
                });
        }

        if (r.TryGetProperty("ram", out var ram) && ram.ValueKind == JsonValueKind.Array)
            foreach (var m in ram.EnumerateArray())
            {
                var manufacturer = GetString(m, "manufacturer");
                var part = GetString(m, "partNumber");
                var brand = GetString(m, "brand");
                var locator = GetString(m, "locator");
                var capacityMb = GetInt(m, "capacityMb") ?? 0;
                var name = string.Join(" ", new[]
                    { (!string.IsNullOrWhiteSpace(brand) && !brand.Equals("unknown", StringComparison.OrdinalIgnoreCase) ? brand.Trim() : manufacturer), part }
                    .Where(x => !string.IsNullOrWhiteSpace(x))
                    .Select(x => x!.Trim())
                    .Distinct(StringComparer.OrdinalIgnoreCase));
                if (string.IsNullOrWhiteSpace(name))
                    name = !string.IsNullOrWhiteSpace(brand) &&
                           !brand.Equals("unknown",
                               StringComparison.OrdinalIgnoreCase)
                        ? brand.Trim()
                        : $"RAM {locator}".Trim();
                var detailParts = new List<string>();
                if (!string.IsNullOrWhiteSpace(locator))
                    detailParts.Add(locator.Trim());
                if (capacityMb > 0)
                    detailParts.Add($"{capacityMb / 1024} GB");
                detailParts.Add(GetString(m, "statusNote") ??
                                GetString(m, "status") ?? "Detected only");
                result.Devices.Add(new NamedDevice
                {
                    Name = name,
                    Detail = string.Join(" · ", detailParts
                        .Where(x => !string.IsNullOrWhiteSpace(x))),
                    Present = true,
                    Category = "ram",
                    Status = GetString(m, "status") ?? "DETECTED ONLY"
                });
            }

        if (r.TryGetProperty("peripherals", out var per) && per.ValueKind == JsonValueKind.Array)
            foreach (var p in per.EnumerateArray())
                if (GetBool(p, "present"))
                    result.Devices.Add(new NamedDevice
                    {
                        Name = GetString(p, "name") ?? "Peripheral",
                        Detail = GetString(p, "status") ?? "",
                        Present = true,
                        Category = (GetString(p, "category") ?? "")
                            .Trim().ToLowerInvariant(),
                        Status = GetString(p, "status") ?? ""
                    });

        if (r.TryGetProperty("gpus", out var gpus) && gpus.ValueKind == JsonValueKind.Array)
            foreach (var g in gpus.EnumerateArray())
                if (GetBool(g, "present"))
                    result.Devices.Add(new NamedDevice
                    {
                        Name = GetString(g, "name") ?? "GPU",
                        Detail = GetString(g, "note") ?? "Detected only",
                        Present = true,
                        Category = "gpu",
                        Status = GetString(g, "status") ?? "DETECTED ONLY"
                    });

        if (r.TryGetProperty("drivers", out var drivers) && drivers.ValueKind == JsonValueKind.Array)
            foreach (var d in drivers.EnumerateArray())
                result.Drivers.Add(new DriverInfo
                {
                    Id = GetString(d, "id") ?? "",
                    Name = GetString(d, "name") ?? "",
                    Family = GetString(d, "family") ?? "",
                    // Engine sends vid/pid as numbers.
                    Vid = NeuroEngineClient.GetUsbId(d, "vid"),
                    Pid = NeuroEngineClient.GetUsbId(d, "pid"),
                    Present = GetBool(d, "present"),
                    State = GetString(d, "state") ?? "",
                    Active = GetBool(d, "active"),
                    Note = GetString(d, "note") ?? "",
                    Zones = GetStrings(d, "zones")
                });

        if (r.TryGetProperty("conflict", out var conflict) && conflict.ValueKind == JsonValueKind.Object)
        {
            result.SafeMode = GetBool(conflict, "safeMode");
            var warning = GetString(conflict, "warning") ??
                          GetString(conflict, "message");
            result.SafeModeWarning =
                string.IsNullOrWhiteSpace(warning) ? null : warning;
        }

        result.ControllableChannels = result.ControllableChannels
            .Where(c => !string.IsNullOrWhiteSpace(c))
            .Distinct(StringComparer.Ordinal).ToList();
        result.Effects = result.Effects
            .Where(e => !string.IsNullOrWhiteSpace(e))
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .Take(128).ToList();
        result.ControllableChannels =
            result.ControllableChannels.Take(64).ToList();
        // Bounded inventory: a hostile/desynced frame cannot make
        // the UI build unbounded rows.
        if (result.Drivers.Count > 256)
            result.Drivers.RemoveRange(256, result.Drivers.Count - 256);
        if (result.Headers.Count > 64)
            result.Headers.RemoveRange(64, result.Headers.Count - 64);
        if (result.Devices.Count > 256)
            result.Devices.RemoveRange(256, result.Devices.Count - 256);
        // Universal catalogue captured from this same reply; it is
        // information only and never authorises a write by itself.
        var extras = NeuroEngineClient.LastDetectExtras;
        result.BoardProfiles = extras.BoardProfiles;
        result.Adapters = extras.Adapters;
        result.RamTotalGb = extras.RamTotalGb;
        result.ControllerVid = extras.ControllerVid;
        result.ControllerPid = extras.ControllerPid;

        // Diagnostics evidence for capability decisions: the exact
        // engine-reported effects list. Without this the
        // preview-only label could not be explained after the fact.
        var verifiedChannelAvailable =
            CapabilityModel.EnabledChannels(result).Count > 0 &&
            SafetyGate.HasVerifiedController(result);
        DiagnosticsLog.Write(LogSeverity.Info, "detect",
            $"ok={result.Ok} controllerPresent=" +
            $"{result.ControllerPresent} safeMode={result.SafeMode} " +
            $"effects=[{string.Join(",", result.Effects)}] " +
            $"controllableChannels=" +
            $"[{string.Join(",", result.ControllableChannels)}] " +
            $"verifiedChannelAvailable={verifiedChannelAvailable}");
        _ = DiagnosticsLog.FlushAsync();

        return result;
    }

    // ---------- apply / restore / off ----------
    // Every write below passes SafetyGate against the last engine
    // detect report before any command is sent. A refused gate is
    // zero writes: no command, no fallback, no substitution.
    // Success is only ever engine-confirmed appliedChannels.

    private ApplyResult? GateRefusal(params SafetyDecision[] decisions)
    {
        if (_shuttingDown)
            return Failed("The app is shutting down, so nothing was sent.",
                unavailable: false, kind: EngineErrorKind.Shutdown);
        if (_needsRedetect)
            return Failed(
                "The connection to the Neuro Engine was interrupted. " +
                "Nothing was repeated automatically; check the " +
                "connection, then detect again before applying.",
                unavailable: true, kind: LastErrorKind == EngineErrorKind.None
                    ? EngineErrorKind.Crash : LastErrorKind);
        foreach (var decision in decisions)
            if (!decision.Allowed)
            {
                var reason = decision.Reason ?? "Nothing was sent.";
                var kind = reason.Contains("Safe mode", StringComparison.Ordinal)
                    ? EngineErrorKind.Conflict
                    : reason.Contains("does not offer", StringComparison.Ordinal) ||
                      reason.Contains("PENDING CAPTURE", StringComparison.Ordinal) ||
                      reason.Contains("detected only", StringComparison.Ordinal)
                        ? EngineErrorKind.Unsupported
                        : reason.Contains("not present", StringComparison.Ordinal) ||
                          reason.Contains("No supported controller", StringComparison.Ordinal)
                            ? EngineErrorKind.DeviceUnavailable
                            : EngineErrorKind.Unsupported;
                SetState(EngineState.Degraded, kind);
                return Failed(reason,
                    unavailable: _lastDetect?.BackendUnavailable == true,
                    kind: kind);
            }
        return null;
    }

    /// <summary>Channel apply. When a look is given (power-on
    /// restoring the last confirmed look) its colour-engine
    /// values are gated and sent, not the current draft's: the
    /// values checked are always the values sent.</summary>
    public async Task<ApplyResult> ApplyAsync(
        string[] channels, string backendEffect, string color,
        int brightness, int speed, AppState s,
        OwnerOperationContext ownerContext,
        PowerLook? look = null)
    {
        if (GateRefusal(
                SafetyGate.ChannelWrite(_lastDetect, channels, ownerContext),
                SafetyGate.EffectWrite(_lastDetect, backendEffect, color,
                    brightness, speed),
                ColourGate(s, look)) is { } refused)
            return refused;
        return await SendApplyAsync(new JsonObject
        {
            ["cmd"] = "apply",
            ["channels"] = Strings(channels),
            ["effect"] = backendEffect,
            ["color"] = color,
            ["brightness"] = brightness,
            ["speed"] = speed,
            // Exact colour mode: neutral transform on the wire,
            // so the fans get the picked colour byte for byte.
            // Hue is always 0 (feature removed). Only an opt-in
            // slider move (exact mode off) sends transform values.
            ["hueShift"] = 0,
            ["colourSaturation"] = ExactOf(s, look)
                ? 50 : look?.ColourSaturation ?? s.ColourSaturation,
            ["colourLightness"] = ExactOf(s, look)
                ? 50 : look?.ColourLightness ?? s.ColourLightness,
            ["gamma"] = ExactOf(s, look)
                ? 100 : look?.Gamma ?? s.Gamma,
            ["redGain"] = ExactOf(s, look)
                ? 100 : look?.RedGain ?? s.RedGain,
            ["greenGain"] = ExactOf(s, look)
                ? 100 : look?.GreenGain ?? s.GreenGain,
            ["blueGain"] = ExactOf(s, look)
                ? 100 : look?.BlueGain ?? s.BlueGain
        }, channels);
    }

    private static bool ExactOf(AppState s, PowerLook? look) =>
        look?.ExactColourMode ?? s.ExactColourMode;

    // The values gated are the values sent: neutral in exact
    // colour mode, hue always 0 (feature removed).
    private static SafetyDecision ColourGate(AppState s,
        PowerLook? look) => ExactOf(s, look)
        ? SafetyGate.ColourEngineValues(0, 50, 50, 100, 100, 100, 100)
        : SafetyGate.ColourEngineValues(0,
            look?.ColourSaturation ?? s.ColourSaturation,
            look?.ColourLightness ?? s.ColourLightness,
            look?.Gamma ?? s.Gamma,
            look?.RedGain ?? s.RedGain,
            look?.GreenGain ?? s.GreenGain,
            look?.BlueGain ?? s.BlueGain);

    /// <summary>OFF is a real apply with effect "off", never a UI trick.</summary>
    public async Task<ApplyResult> PowerOffAsync(
        string[] channels, AppState s,
        OwnerOperationContext ownerContext)
    {
        var off = _lastDetect?.Effects.FirstOrDefault(e =>
            EffectRegistry.Normalize(e) == "off")?.Trim();
        if (GateRefusal(
                SafetyGate.ChannelWrite(_lastDetect, channels, ownerContext),
                SafetyGate.EffectWrite(_lastDetect, off, "#000000",
                    s.Brightness, s.Speed)) is { } refused)
            return refused;
        return await SendApplyAsync(new JsonObject
        {
            ["cmd"] = "apply",
            ["channels"] = Strings(channels),
            ["effect"] = off,
            ["color"] = "#000000",
            ["brightness"] = s.Brightness,
            ["speed"] = s.Speed
        }, channels);
    }

    public async Task<ApplyResult> RestoreAsync(
        string[] channels, OwnerOperationContext ownerContext)
    {
        if (GateRefusal(SafetyGate.ChannelWrite(
                _lastDetect, channels, ownerContext))
                is { } refused)
            return refused;
        try
        {
            var r = await CallAsync(new JsonObject
            {
                ["cmd"] = "restore",
                ["channels"] = Strings(channels)
            });
            if (r is null) return Failed("Neuro Engine is unavailable.", unavailable: true);
            var restored = Filter(GetStrings(r.Value, "restoredChannels"), channels);
            if (restored.Count == 0)
                restored = Filter(GetStrings(r.Value, "appliedChannels"), channels);
            var ok = GetBool(r.Value, "ok") && restored.Count > 0;
            if (GetBool(r.Value, "safeMode") || GetBool(r.Value, "halted"))
            {
                _needsRedetect = true;
                if (_lastDetect is not null) _lastDetect.SafeMode = true;
            }
            return new ApplyResult
            {
                Ok = ok,
                AppliedChannels = restored,
                SkippedChannels = Filter(GetStrings(r.Value, "skippedChannels"), channels),
                Error = ok ? GetString(r.Value, "error")
                    : GetString(r.Value, "error") ?? "Neuro Engine did not confirm lighting restoration.",
                SafeMode = GetBool(r.Value, "safeMode"),
                Halted = GetBool(r.Value, "halted")
            };
        }
        catch (Exception ex)
        {
            _needsRedetect = true;
            return Failed(ex.Message, unavailable: true);
        }
    }

    private async Task<ApplyResult> SendApplyAsync(
        JsonObject command, string[] channels)
    {
        try
        {
            var r = await CallAsync(command);
            if (r is null) return Failed("Neuro Engine is unavailable.", unavailable: true);
            var applied = Filter(GetStrings(r.Value, "appliedChannels"), channels);
            var skipped = Filter(GetStrings(r.Value, "skippedChannels"), channels);
            // ok:true alone is never success, and a partial apply
            // (some requested channels skipped) is never reported
            // as a full success.
            var ok = GetBool(r.Value, "ok") && applied.Count > 0;
            if (GetBool(r.Value, "safeMode") || GetBool(r.Value, "halted"))
            {
                // Conflict/halt: freeze writes until a fresh
                // conflict-free detect. Partially applied channels
                // stay exactly as confirmed; skipped channels are
                // never retried automatically.
                _needsRedetect = true;
                if (_lastDetect is not null) _lastDetect.SafeMode = true;
            }
            // Partial is its own kind, distinct from success and
            // from total failure, and skipped channels stay skipped.
            var partial = applied.Count > 0 &&
                (skipped.Count > 0 || applied.Count < channels.Length);
            var kind = GetBool(r.Value, "safeMode")
                ? EngineErrorKind.Conflict
                : partial ? EngineErrorKind.Partial
                : ok ? EngineErrorKind.None
                : EngineErrorKind.DeviceUnavailable;
            SetState(ok && !partial
                    ? EngineState.Ready : EngineState.Degraded, kind);
            return new ApplyResult
            {
                Ok = ok,
                AppliedChannels = applied,
                SkippedChannels = skipped,
                Error = ok ? GetString(r.Value, "error")
                    : GetString(r.Value, "error") ??
                      "Neuro Engine did not confirm the lighting change.",
                SafeMode = GetBool(r.Value, "safeMode"),
                Halted = GetBool(r.Value, "halted"),
                ErrorKind = kind
            };
        }
        catch (Exception ex)
        {
            // Connection failure mid-write: the operation may or may
            // not have reached the hardware, so it is never repeated
            // automatically. A fresh detect is required first.
            _needsRedetect = true;
            SetState(EngineState.Unavailable, Classify(ex));
            return Failed(ex.Message, unavailable: true,
                kind: Classify(ex));
        }
    }

    // ---------- EXPERIMENTAL drivers ----------

    /// <summary>
    /// Per-driver apply, gated here against the last detect report:
    /// the driver must have been reported by the engine, PENDING
    /// CAPTURE / BLOCKED / detected-only drivers are zero-write,
    /// and EXPERIMENTAL needs both confirmations for this device
    /// on this attempt. The engine re-checks every gate as well.
    /// </summary>
    public async Task<(bool Ok, string? Message)> DriverApplyAsync(
        string driverId, string zoneId, string effect, string color,
        int brightness, int speed, bool ownerPresent, bool optIn,
        int ledCount = 0)
    {
        if (_shuttingDown || _needsRedetect)
            return (false,
                "Lighting writes are paused until a fresh detect " +
                "succeeds; nothing was sent or repeated.");
        var gate = SafetyGate.DriverWrite(_lastDetect, driverId, zoneId,
            ownerPresent, optIn, ledCount);
        if (!gate.Allowed) return (false, gate.Reason);
        var effectGate = SafetyGate.EffectWrite(
            _lastDetect, effect, color, brightness, speed);
        if (!effectGate.Allowed) return (false, effectGate.Reason);
        try
        {
            var r = await CallAsync(new JsonObject
            {
                ["cmd"] = "driver-apply",
                ["driverId"] = driverId,
                ["zoneId"] = zoneId,
                ["effect"] = effect,
                ["color"] = color,
                ["brightness"] = brightness,
                ["speed"] = speed,
                ["ledCount"] = ledCount,
                ["ownerPresentConfirmed"] = ownerPresent,
                ["experimentalOptIn"] = optIn
            });
            if (r is null) return (false, "Neuro Engine is unavailable.");
            var applied = GetStrings(r.Value, "applied");
            var ok = GetBool(r.Value, "ok") && applied.Contains(driverId);
            if (GetBool(r.Value, "safeMode") || GetBool(r.Value, "halted"))
            {
                _needsRedetect = true;
                if (_lastDetect is not null) _lastDetect.SafeMode = true;
            }
            return (ok, GetString(r.Value, "message") ?? GetString(r.Value, "error") ??
                        (ok ? "Applied." : "Neuro Engine did not confirm the driver apply."));
        }
        catch (Exception ex)
        {
            _needsRedetect = true;
            return (false, ex.Message);
        }
    }

    // ---------- profiles ----------

    public async Task<List<string>> ProfileListAsync() =>
        (await ProfileListWithStatusAsync()).Profiles;

    /// <summary>
    /// Profile list with honest failure: an engine error is
    /// reported as an error, never as "no profiles saved".
    /// Names are bounded, de-duplicated and shape-checked; a
    /// name that could become a path is dropped, not displayed
    /// as an actionable profile.
    /// </summary>
    public async Task<(List<string> Profiles, string? Error)>
        ProfileListWithStatusAsync()
    {
        try
        {
            var r = await CallAsync(
                new JsonObject { ["cmd"] = "profile-list" });
            if (r is null)
                return (new List<string>(),
                    "Neuro Engine is unavailable, so profiles " +
                    "could not be loaded.");
            if (!GetBool(r.Value, "ok"))
                return (new List<string>(),
                    GetString(r.Value, "error") ??
                    "Neuro Engine did not return the profile list.");
            var profiles = GetStrings(r.Value, "profiles")
                .Where(name => SafetyGate.ProfileName(name).Allowed)
                .Select(name => name.Trim())
                .Distinct(StringComparer.Ordinal)
                .Take(256)
                .ToList();
            return (profiles, null);
        }
        catch (Exception ex)
        {
            return (new List<string>(), ex.Message);
        }
    }

    /// <summary>
    /// Save the current look as a profile, Electron shape: the
    /// effect sends color and no colors. The effect name is the
    /// engine-reported name passed by the caller, gated here
    /// against the last detect; a preview-only effect is refused,
    /// never saved under a guessed or substituted name.
    /// </summary>
    public async Task<(bool Ok, string? Error)> ProfileSaveAsync(
        string name, AppState s, string backendEffect,
        OwnerOperationContext ownerContext)
    {
        if (_shuttingDown || _needsRedetect)
            return (false,
                "Lighting writes are paused until a fresh detect succeeds.");
        var nameGate = SafetyGate.ProfileName(name);
        if (!nameGate.Allowed) return (false, nameGate.Reason);
        var effect = backendEffect;
        var gate = SafetyGate.EffectWrite(_lastDetect, effect, s.Color,
            s.Brightness, s.Speed);
        if (GateRefusal(
                SafetyGate.ChannelWrite(
                    _lastDetect, s.Selected, ownerContext),
                gate,
                SafetyGate.ColourEngineValues(s)) is { } refused)
            return (false, refused.Error);
        try
        {
            var command = new JsonObject
            {
                ["cmd"] = "profile-save",
                ["name"] = name.Trim(),
                ["channels"] = Strings(s.Selected),
                ["effect"] = effect,
                ["color"] = s.Color
            };
            command["brightness"] = s.Brightness;
            command["speed"] = s.Speed;
            command["hueShift"] = 0;
            command["colourSaturation"] =
                s.ExactColourMode ? 50 : s.ColourSaturation;
            command["colourLightness"] =
                s.ExactColourMode ? 50 : s.ColourLightness;
            command["gamma"] = s.ExactColourMode ? 100 : s.Gamma;
            command["redGain"] = s.ExactColourMode ? 100 : s.RedGain;
            command["greenGain"] =
                s.ExactColourMode ? 100 : s.GreenGain;
            command["blueGain"] =
                s.ExactColourMode ? 100 : s.BlueGain;
            var r = await CallAsync(command);
            if (r is null) return (false, "Neuro Engine is unavailable.");
            var error = GetString(r.Value, "error");
            return (GetBool(r.Value, "ok") && error is null,
                error ?? (GetBool(r.Value, "ok") ? null
                    : "Neuro Engine did not confirm the profile save."));
        }
        catch (Exception ex)
        {
            // Uncertain write: never repeated automatically.
            _needsRedetect = true;
            return (false, ex.Message);
        }
    }

    /// <summary>
    /// Load a saved profile without applying it. The command is
    /// evidenced in the Electron protocol (profile-load {name},
    /// electron/nrgb-core.js) and in the bundled engine. Read-only:
    /// it changes no lighting. Returns the parsed profile, or an
    /// honest error; a profile the engine did not return is never
    /// fabricated from the local mirror here.
    /// </summary>
    public async Task<(SavedProfileInfo? Profile, string? Error)>
        ProfileLoadAsync(string name)
    {
        var nameGate = SafetyGate.ProfileName(name);
        if (!nameGate.Allowed) return (null, nameGate.Reason);
        if (_shuttingDown)
            return (null, "The app is shutting down, so nothing was sent.");
        try
        {
            var r = await CallAsync(new JsonObject
            {
                ["cmd"] = "profile-load",
                ["name"] = name.Trim()
            });
            if (r is null) return (null, "Neuro Engine is unavailable.");
            var profile = ParseProfile(r.Value, name.Trim());
            if (profile is null || !GetBool(r.Value, "ok"))
                return (null, GetString(r.Value, "error") ??
                    "Neuro Engine did not return that profile.");
            return (profile, null);
        }
        catch (Exception ex) { return (null, ex.Message); }
    }

    /// <summary>
    /// Parse the "profile" object an engine reply carried, verbatim
    /// (Electron normalizeProfile). Null when the reply carried no
    /// profile object at all.
    /// </summary>
    internal static SavedProfileInfo? ParseProfile(
        JsonElement reply, string fallbackName)
    {
        if (reply.ValueKind != JsonValueKind.Object ||
            !reply.TryGetProperty("profile", out var data) ||
            data.ValueKind != JsonValueKind.Object)
            return null;
        return new SavedProfileInfo
        {
            Name = GetString(data, "name") ?? fallbackName,
            Channels = GetStrings(data, "channels"),
            Effect = GetString(data, "effect"),
            Color = GetString(data, "color"),
            Colors = GetStrings(data, "colors"),
            Brightness = GetInt(data, "brightness"),
            Speed = GetInt(data, "speed"),
            HueShift = GetInt(data, "hueShift"),
            ColourSaturation = GetInt(data, "colourSaturation"),
            ColourLightness = GetInt(data, "colourLightness"),
            Gamma = GetInt(data, "gamma"),
            RedGain = GetInt(data, "redGain"),
            GreenGain = GetInt(data, "greenGain"),
            BlueGain = GetInt(data, "blueGain")
        };
    }

    /// <summary>
    /// Set one ARGB header's LED count. The command is evidenced in
    /// the Electron protocol (set-led-count {channels:[one], count},
    /// electron/nrgb-core.js) and in the bundled engine, and is
    /// gated by SafetyGate.LedCountWrite against the last detect:
    /// argb header with a reported maxLeds, authorised and
    /// controllable, count 1..min(maxLeds, 120). Success is only
    /// the engine's ok answer; the local header record is updated
    /// only then.
    /// </summary>
    public async Task<(bool Ok, string? Error)> SetLedCountAsync(
        string channel, int count,
        OwnerOperationContext ownerContext)
    {
        if (GateRefusal(SafetyGate.LedCountWrite(
                _lastDetect, channel, count, ownerContext)) is { } refused)
            return (false, refused.Error);
        try
        {
            var r = await CallAsync(new JsonObject
            {
                ["cmd"] = "set-led-count",
                ["channels"] = Strings(new[] { channel }),
                ["count"] = count
            });
            if (r is null) return (false, "Neuro Engine is unavailable.");
            var error = GetString(r.Value, "error");
            var ok = GetBool(r.Value, "ok") && error is null;
            if (ok && _lastDetect is not null)
                foreach (var header in _lastDetect.Headers)
                    if (header.Key == channel)
                        header.ConfiguredLeds = count;
            return (ok, error ?? (ok ? null
                : "Neuro Engine did not confirm the LED count."));
        }
        catch (Exception ex)
        {
            _needsRedetect = true;
            return (false, ex.Message);
        }
    }

    public async Task<ApplyResult> ProfileApplyAsync(
        string name, string[] channels,
        OwnerOperationContext ownerContext)
    {
        var nameGate = SafetyGate.ProfileName(name);
        if (!nameGate.Allowed)
            return Failed(nameGate.Reason ?? "Invalid profile name.",
                unavailable: false);
        if (GateRefusal(SafetyGate.ChannelWrite(
                _lastDetect, channels, ownerContext))
                is { } refused)
            return refused;
        // Gradient feature removed (v1.9): a legacy gradient
        // profile is never applied to the hardware. Load first
        // (read-only); a gradient/custom profile, or one carrying
        // colors[], is refused whole and nothing is sent. The
        // screen-side restore maps such a look to Static.
        var (saved, loadError) = await ProfileLoadAsync(name);
        if (saved is null)
            return Failed(loadError ??
                "The saved profile could not be checked, so it was " +
                "not applied and nothing was sent.",
                unavailable: false);
        if (EffectRegistry.IsLegacyGradientName(saved.Effect) ||
            saved.Colors.Count > 0)
            return Failed(
                "This profile uses the removed gradient feature, " +
                "so it was not applied and nothing was sent. " +
                "Delete it or save a new profile.",
                unavailable: false);
        // Exact colour (v1.9 blue / colour-grading fix): the
        // engine's profile-apply re-applied the profile's saved
        // saturation/lightness/gamma/gain transform (and any old
        // hue) on the hardware, while the screen restore forces
        // exact colour mode ON -- preview and fans disagreed,
        // worst on blue. A profile is a colour choice, so it is
        // applied through the normal apply command with the
        // saved colour byte for byte and a neutral transform,
        // to the requested channels only. Missing fields are
        // refused whole; nothing is invented or clamped.
        if (saved.Effect is null || saved.Color is null ||
            saved.Brightness is null || saved.Speed is null)
            return Failed(
                "This profile is missing its effect, colour, " +
                "brightness or speed, so it was not applied and " +
                "nothing was sent.",
                unavailable: false);
        if (GateRefusal(SafetyGate.EffectWrite(
                _lastDetect, saved.Effect, saved.Color,
                saved.Brightness.Value, saved.Speed.Value))
                is { } effectRefused)
            return effectRefused;
        var result = await SendApplyAsync(new JsonObject
        {
            ["cmd"] = "apply",
            ["channels"] = Strings(channels),
            ["effect"] = saved.Effect,
            ["color"] = saved.Color,
            ["brightness"] = saved.Brightness.Value,
            ["speed"] = saved.Speed.Value,
            ["hueShift"] = 0,
            ["colourSaturation"] = 50,
            ["colourLightness"] = 50,
            ["gamma"] = 100,
            ["redGain"] = 100,
            ["greenGain"] = 100,
            ["blueGain"] = 100
        }, channels);
        // The loaded profile the caller restores the screen
        // from (exact colour mode, saved transform bypassed).
        result.Profile = saved;
        return result;
    }

    public async Task<(bool Ok, string? Error)> ProfileDeleteAsync(string name)
    {
        if (_shuttingDown)
            return (false, "The app is shutting down, so nothing was sent.");
        if (_needsRedetect)
            return (false, "Writes are paused until a fresh detect succeeds.");
        var nameGate = SafetyGate.ProfileName(name);
        if (!nameGate.Allowed) return (false, nameGate.Reason);
        try
        {
            var r = await CallAsync(new JsonObject
            {
                ["cmd"] = "profile-delete",
                ["name"] = name.Trim()
            });
            if (r is null) return (false, "Neuro Engine is unavailable.");
            var error = GetString(r.Value, "error");
            return (GetBool(r.Value, "ok") && error is null,
                error ?? (GetBool(r.Value, "ok") ? null
                    : "Neuro Engine did not confirm the profile delete."));
        }
        catch (Exception ex)
        {
            _needsRedetect = true;
            return (false, ex.Message);
        }
    }

    // ---------- helpers ----------

    private static ApplyResult Failed(
        string error, bool unavailable,
        EngineErrorKind kind = EngineErrorKind.Unknown) => new()
    {
        Ok = false,
        Error = error,
        BackendUnavailable = unavailable,
        ErrorKind = kind
    };

    private static List<string> Filter(List<string> values, string[] allowed) =>
        values.Where(allowed.Contains).Distinct().ToList();

    private static bool GetBool(JsonElement e, string name) =>
        e.ValueKind == JsonValueKind.Object &&
        e.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.True;

    private static string? GetString(JsonElement e, string name) =>
        e.ValueKind == JsonValueKind.Object &&
        e.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.String
            ? v.GetString()
            : null;

    private static int? GetInt(JsonElement e, string name) =>
        e.ValueKind == JsonValueKind.Object &&
        e.TryGetProperty(name, out var v) &&
        v.ValueKind == JsonValueKind.Number &&
        v.TryGetDouble(out var n) && double.IsFinite(n)
            ? (int)Math.Round(n)
            : null;

    private static List<string> GetStrings(JsonElement e, string name)
    {
        var list = new List<string>();
        if (e.ValueKind == JsonValueKind.Object &&
            e.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.Array)
            foreach (var item in v.EnumerateArray())
                if (item.ValueKind == JsonValueKind.String && item.GetString() is { } s)
                    list.Add(s);
        return list;
    }

    private static int? PositiveOrNull(int? v) => v is > 0 ? v : null;

    /// <summary>
    /// Lifecycle/device event handling. A disconnected or resumed
    /// device is never assumed controllable: capabilities are
    /// dropped, writes block, and only a fresh detect refreshes
    /// them. Saved settings/profiles are preserved and nothing is
    /// auto-reapplied. Confirmed vs requested stays separate in
    /// LightingTruth; this layer only gates the engine channel.
    /// </summary>
    public LifecycleDecision OnLifecycleEvent(LifecycleEvent evt, bool busy = false)
    {
        var decision = LifecyclePolicy.Decide(evt, busy);
        DiagnosticsLog.Write(LogSeverity.Info, "lifecycle",
            $"{evt}: {decision.TextLabel}");
        if (evt == LifecycleEvent.DpiChanged) return decision;
        if (decision.BlockWrites || decision.RequireRedetect)
        {
            _needsRedetect = true;
            if (decision.RefreshCapabilities) _lastDetect = null;
            SetState(EngineState.Degraded,
                evt is LifecycleEvent.DeviceRemoved or
                    LifecycleEvent.DeviceRemovalDuringApply
                    ? EngineErrorKind.DeviceUnavailable
                    : LastErrorKind);
        }
        if (evt is LifecycleEvent.Shutdown or LifecycleEvent.SignOut)
            _shuttingDown = true;
        return decision;
    }

    /// <summary>
    /// Safe shutdown: refuse new writes first, then close the
    /// engine channel (stdin close, bounded wait, stop only our
    /// own child). No lighting command is sent during shutdown.
    /// </summary>
    private int _disposed;

    public async Task ShutdownAsync()
    {
        // Close-while-busy: new writes refuse immediately; the
        // channel close below is bounded (stdin close, 2s wait,
        // stop only our own child), so no orphan survives and an
        // unanswered write stays uncertain, never repeated.
        // Taking the start gate means a concurrent engine start
        // cannot create a fresh process after shutdown began.
        _shuttingDown = true;
        SetState(EngineState.ShuttingDown, EngineErrorKind.Shutdown);
        try
        {
            await _startGate.WaitAsync();
            try
            {
                if (_client is not null) await _client.DisposeAsync();
                _client = null;
            }
            finally
            {
                _startGate.Release();
            }
        }
        catch (ObjectDisposedException)
        {
            // Already disposed; shutdown stays a no-op.
        }
        SetState(EngineState.Stopped, EngineErrorKind.None);
        await DiagnosticsLog.FlushAsync();
    }

    public async ValueTask DisposeAsync()
    {
        if (Interlocked.Exchange(ref _disposed, 1) == 1) return;
        await ShutdownAsync();
        _startGate.Dispose();
    }
}
