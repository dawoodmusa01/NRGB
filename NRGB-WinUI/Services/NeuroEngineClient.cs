using System.Diagnostics;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// The parts of a detect answer the typed service surface does not
/// carry yet: the universal board/adapter catalogue, total RAM and
/// the controller USB ids. Captured verbatim from the engine's own
/// reply; empty when the engine did not report them, never invented.
/// </summary>
public sealed class DetectExtras
{
    public List<BoardProfileInfo> BoardProfiles { get; init; } = new();
    public List<AdapterInfo> Adapters { get; init; } = new();
    public double? RamTotalGb { get; init; }
    public string? ControllerVid { get; init; }
    public string? ControllerPid { get; init; }
}

/// <summary>
/// Talks to our own Neuro Engine (neuro-engine.exe beside the app).
///
/// Real protocol: line-delimited JSON over stdin/stdout, flat
/// command objects like {"cmd":"detect"}, one command at a time,
/// no request ids. Requests are therefore serialised here. There
/// is no id/payload envelope and no stub backend. Frames are
/// size-bounded both ways: an oversize frame is refused whole,
/// never truncated.
/// </summary>
public sealed class NeuroEngineClient : IAsyncDisposable
{
    private readonly Process _proc;
    private readonly StreamWriter _stdin;
    private readonly StreamReader _stdout;
    private readonly SemaphoreSlim _gate = new(1, 1);
    private int _disposed;

    private static long _nextSession;

    /// <summary>
    /// Session isolation: every engine process is one session.
    /// Replies belong to the session that asked; a restarted
    /// engine is a new session and can never answer for the old
    /// one, so a stale reply cannot confirm a newer request.
    /// </summary>
    public long SessionId { get; } =
        Interlocked.Increment(ref _nextSession);

    /// <summary>Bounded, redacted tail of engine stderr.</summary>
    private readonly Queue<string> _stderrTail = new();
    public const int MaxStderrLines = 50;
    public IReadOnlyList<string> StderrTail
    {
        get { lock (_stderrTail) return _stderrTail.ToList(); }
    }

    /// <summary>Outgoing frame ceiling; larger commands are refused.</summary>
    public const int MaxCommandChars = 64 * 1024;

    /// <summary>Incoming frame ceiling; larger replies are refused
    /// and the child is restarted, because the stream is desynced.</summary>
    public const int MaxReplyChars = 4 * 1024 * 1024;

    /// <summary>
    /// The one live engine channel. The service owns the lifecycle;
    /// this only exposes the same serialised channel so read-only
    /// diagnostics can ask the same engine process. A second engine
    /// process is never started for diagnostics.
    /// </summary>
    public static NeuroEngineClient? Current { get; private set; }

    /// <summary>Universal catalogue from the last detect reply.</summary>
    public static DetectExtras LastDetectExtras { get; private set; } = new();

    public bool IsRunning
    {
        get { try { return !_proc.HasExited; } catch { return false; } }
    }

    public NeuroEngineClient(string exePath)
    {
        var psi = new ProcessStartInfo
        {
            FileName = exePath,
            WorkingDirectory = Path.GetDirectoryName(exePath) ?? AppContext.BaseDirectory,
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            UseShellExecute = false,
            CreateNoWindow = true,
            StandardOutputEncoding = Encoding.UTF8,
            StandardInputEncoding = Encoding.UTF8
        };
        _proc = Process.Start(psi)
            ?? throw new InvalidOperationException("Neuro Engine failed to start.");
        _stdin = _proc.StandardInput;
        _stdout = _proc.StandardOutput;
        Current = this;
        // A new engine session starts with no catalogue: a stale
        // snapshot from a previous process must never describe
        // this one.
        LastDetectExtras = new DetectExtras();
        // Drain stderr independently of stdout so a full pipe can
        // never block the engine or deadlock a reply (stdout and
        // stderr are separate streams, drained separately). Only a
        // bounded, redacted tail is kept for diagnostics, and a
        // line with no newline is capped while reading, never
        // buffered whole.
        _ = Task.Run(async () =>
        {
            try
            {
                var buffer = new char[4096];
                var line = new StringBuilder();
                var discarding = false;
                int read;
                while ((read = await _proc.StandardError.ReadAsync(
                           buffer.AsMemory(0, buffer.Length))) > 0)
                {
                    for (var i = 0; i < read; i++)
                    {
                        var ch = buffer[i];
                        if (ch == '\n')
                        {
                            if (!discarding && line.Length > 0)
                                lock (_stderrTail)
                                {
                                    _stderrTail.Enqueue(
                                        DiagnosticsLog.Redact(
                                            line.ToString().TrimEnd('\r')));
                                    while (_stderrTail.Count >
                                           MaxStderrLines)
                                        _stderrTail.Dequeue();
                                }
                            line.Clear();
                            discarding = false;
                        }
                        else if (!discarding)
                        {
                            if (line.Length >= 512) discarding = true;
                            else line.Append(ch);
                        }
                    }
                }
            }
            catch { /* engine gone */ }
        });
    }

    /// <summary>Send one flat command, wait for its one reply line.</summary>
    public async Task<JsonElement> SendAsync(
        JsonObject command, int timeoutMs = 20000,
        CancellationToken cancellationToken = default)
    {
        // Cancellation while queued is a clean zero-write cancel:
        // nothing has been sent to the engine yet.
        try
        {
            await _gate.WaitAsync(cancellationToken);
        }
        catch (ObjectDisposedException)
        {
            throw new EngineProtocolException(
                EngineErrorKind.Shutdown,
                "Neuro Engine channel is closed; nothing was sent.");
        }
        try
        {
            if (_disposed == 1 || !IsRunning)
                throw new EngineProtocolException(
                    _disposed == 1
                        ? EngineErrorKind.Shutdown
                        : EngineErrorKind.Crash,
                    "Neuro Engine is not running.");
            var json = command.ToJsonString();
            if (json.Length > MaxCommandChars)
                throw new InvalidOperationException(
                    "Command frame is oversize and was refused, not truncated.");
            using var cts = CancellationTokenSource.CreateLinkedTokenSource(
                cancellationToken);
            cts.CancelAfter(Math.Clamp(timeoutMs, 1000, 120000));
            try
            {
                // The write itself is time-bounded too: a wedged
                // engine that stops reading stdin must not hold
                // the serialised channel (and every later command)
                // forever. On timeout the child is stopped and
                // the command is never repeated.
                await _stdin.WriteLineAsync(
                    json.AsMemory(), cts.Token);
                await _stdin.FlushAsync(cts.Token);
            }
            catch (OperationCanceledException)
            {
                StopChild();
                throw new EngineProtocolException(
                    cancellationToken.IsCancellationRequested
                        ? EngineErrorKind.Cancelled
                        : EngineErrorKind.Timeout,
                    "Neuro Engine did not accept the command in " +
                    "time; it was not repeated.");
            }
            catch (Exception ex) when (ex is IOException or ObjectDisposedException)
            {
                throw new EngineProtocolException(
                    EngineErrorKind.Crash,
                    "Neuro Engine stopped before the command was sent.");
            }
            string? line;
            try
            {
                line = await ReadLineBoundedAsync(cts.Token);
            }
            catch (OperationCanceledException)
            {
                // Timeout or caller cancellation after the command
                // was sent: the result is uncertain. A late reply
                // would be mistaken for the next command's answer,
                // so the child is stopped; only our own child is
                // ever stopped, and the command is never repeated.
                StopChild();
                if (cancellationToken.IsCancellationRequested)
                    throw new EngineProtocolException(
                        EngineErrorKind.Cancelled,
                        "Cancelled after sending; the result is " +
                        "uncertain and was not repeated.");
                throw new EngineProtocolException(
                    EngineErrorKind.Timeout,
                    "Neuro Engine did not answer in time.");
            }
            catch (Exception ex) when (ex is IOException or
                                       ObjectDisposedException)
            {
                // Channel closed under an in-flight command (app
                // shutdown): uncertain, never repeated.
                throw new EngineProtocolException(
                    _disposed == 1
                        ? EngineErrorKind.Shutdown
                        : EngineErrorKind.Crash,
                    "Neuro Engine stopped before answering; the " +
                    "result is uncertain and was not repeated.");
            }
            if (string.IsNullOrWhiteSpace(line))
            {
                // Blank frame = desync; a following real reply
                // must never answer the next command.
                StopChild();
                throw new EngineProtocolException(
                    EngineErrorKind.Crash,
                    "Neuro Engine stopped before answering.");
            }
            JsonDocument doc;
            try
            {
                doc = JsonDocument.Parse(line);
            }
            catch (JsonException)
            {
                // Malformed frame: stream is desynced, reject whole
                // and stop the child rather than guessing.
                StopChild();
                throw new EngineProtocolException(
                    EngineErrorKind.MalformedResponse,
                    "Neuro Engine reply was malformed and was rejected.");
            }
            using var _doc = doc;
            var reply = doc.RootElement.Clone();
            try
            {
                EngineResponseValidation.Validate(reply);
            }
            catch (EngineProtocolException)
            {
                StopChild();
                throw;
            }
            CaptureDetectExtras(reply);
            return reply;
        }
        finally
        {
            // Dispose may have raced this command; releasing a
            // disposed gate must not mask the real outcome.
            try { _gate.Release(); }
            catch (ObjectDisposedException) { /* shutting down */ }
        }
    }

    /// <summary>Bytes read past a reply newline, kept for the next reply.</summary>
    private string _pendingReply = "";

    /// <summary>
    /// Read one reply line with a hard size ceiling. An oversize
    /// frame is refused whole (never truncated into a parseable
    /// lie) and the child is stopped, because the remaining bytes
    /// would desync every later reply.
    /// </summary>
    private async Task<string?> ReadLineBoundedAsync(CancellationToken token)
    {
        var buffer = new char[8192];
        var builder = new StringBuilder(_pendingReply);
        _pendingReply = "";
        // Scan only newly arrived text: re-scanning the whole
        // frame after every chunk is quadratic on a large (but
        // legitimate) catalogue reply.
        var scanned = 0;
        while (true)
        {
            for (var i = scanned; i < builder.Length; i++)
            {
                if (builder[i] != '\n') continue;
                var line = builder.ToString(0, i).TrimEnd('\r');
                _pendingReply = builder.ToString(
                    i + 1, builder.Length - i - 1);
                return line;
            }
            scanned = builder.Length;
            if (builder.Length > MaxReplyChars)
            {
                StopChild();
                throw new EngineProtocolException(
                    EngineErrorKind.OversizedResponse,
                    "Neuro Engine reply frame is oversize and was refused, not truncated.");
            }
            var read = await _stdout.ReadAsync(
                buffer.AsMemory(0, buffer.Length), token);
            if (read == 0)
                return builder.Length == 0 ? null : builder.ToString();
            builder.Append(buffer, 0, read);
        }
    }

    // ---------- diagnostics (read-only + release) ----------

    /// <summary>
    /// One payload-free diagnostics command: getStatus, getConflicts,
    /// getCapabilities or releaseOwnership. Release only drops the
    /// engine's local selection state; it sends no lighting command.
    /// The answer is shown exactly as reported, never summarised
    /// into a success the engine did not state.
    /// </summary>
    /// <summary>The only payload-free commands this channel will
    /// ever send. Anything else is refused before it is sent.</summary>
    private static readonly string[] DiagnosticCommands =
        { "getStatus", "getConflicts", "getCapabilities", "releaseOwnership" };

    public async Task<DiagnosticResult> DiagnosticAsync(string cmd, string failure)
    {
        if (!DiagnosticCommands.Contains(cmd, StringComparer.Ordinal))
            return new DiagnosticResult
            {
                Ok = false,
                Error = "That diagnostics command is not allowed, so nothing was sent.",
                BackendUnavailable = false
            };
        try
        {
            var reply = await SendAsync(
                new JsonObject { ["cmd"] = cmd });
            return ParseDiagnosticResult(reply, failure);
        }
        catch (Exception ex)
        {
            return new DiagnosticResult
            {
                Ok = false,
                Error = ex.Message,
                BackendUnavailable = true
            };
        }
    }

    public static DiagnosticResult ParseDiagnosticResult(JsonElement reply, string failure)
    {
        var ok = GetBool(reply, "ok");
        return new DiagnosticResult
        {
            Ok = ok,
            Error = GetString(reply, "error") ?? (ok ? null : failure),
            Rows = DiagnosticRows(reply),
            BackendUnavailable = GetBool(reply, "backendUnavailable")
        };
    }

    /// <summary>
    /// Rows only from fields the engine actually sent: scalars
    /// verbatim, lists as names or counts, nested objects flattened
    /// one level. Conflict details stay generic: another app's name
    /// or free-form message is never shown verbatim.
    /// </summary>
    /// <summary>Hard caps so a huge reply can never freeze the page.</summary>
    public const int MaxDiagnosticRows = 64;
    public const int MaxDiagnosticValueChars = 512;

    private static string BoundedDiagnosticText(string text)
    {
        var redacted = DiagnosticsLog.Redact(text);
        return redacted.Length <= MaxDiagnosticValueChars
            ? redacted
            : redacted[..MaxDiagnosticValueChars] + "…";
    }

    public static List<DiagnosticRow> DiagnosticRows(JsonElement reply)
    {
        var rows = new List<DiagnosticRow>();
        if (reply.ValueKind != JsonValueKind.Object) return rows;
        foreach (var field in reply.EnumerateObject())
        {
            if (rows.Count >= MaxDiagnosticRows) break;
            if (field.Name is "ok" or "error" or "backendUnavailable") continue;
            // Conflict details stay generic at any nesting level:
            // another app's name or free-form message is never
            // shown verbatim.
            if (field.Name is "vendorApp" or "message" &&
                field.Value.ValueKind == JsonValueKind.String &&
                !string.IsNullOrWhiteSpace(field.Value.GetString()))
            {
                rows.Add(new DiagnosticRow(field.Name,
                    "Another lighting app or vendor service may be controlling this device."));
                continue;
            }
            var scalar = DiagnosticValue(field.Value);
            if (scalar is not null)
            {
                rows.Add(new DiagnosticRow(
                    BoundedDiagnosticText(field.Name),
                    BoundedDiagnosticText(scalar)));
                continue;
            }
            if (field.Value.ValueKind != JsonValueKind.Object) continue;
            foreach (var sub in field.Value.EnumerateObject())
            {
                if (rows.Count >= MaxDiagnosticRows) break;
                var subScalar = DiagnosticValue(sub.Value);
                if (subScalar is null) continue;
                var shown = (field.Name == "conflict" &&
                             sub.Name is "vendorApp" or "message") ||
                            sub.Name is "vendorApp"
                    ? "Another lighting app or vendor service may be controlling this device."
                    : BoundedDiagnosticText(subScalar);
                rows.Add(new DiagnosticRow(
                    BoundedDiagnosticText($"{field.Name}.{sub.Name}"),
                    shown));
            }
        }
        return rows;
    }

    private static string? DiagnosticValue(JsonElement value)
    {
        switch (value.ValueKind)
        {
            case JsonValueKind.String:
                var text = value.GetString();
                return string.IsNullOrWhiteSpace(text) ? null : text;
            case JsonValueKind.Number:
                return value.GetRawText();
            case JsonValueKind.True:
                return "Yes";
            case JsonValueKind.False:
                return "No";
            case JsonValueKind.Array:
            {
                // Bounded: a catalogue array must not render
                // hundreds of names into one diagnostics row.
                var count = value.GetArrayLength();
                var names = new List<string>();
                foreach (var entry in value.EnumerateArray())
                {
                    if (names.Count >= 12) break;
                    var name = entry.ValueKind == JsonValueKind.String
                        ? entry.GetString()
                        : GetString(entry, "name") ?? GetString(entry, "id") ??
                          GetString(entry, "label");
                    if (!string.IsNullOrEmpty(name))
                        names.Add(name.Length <= 80 ? name : name[..80]);
                }
                if (names.Count > 0)
                    return string.Join(", ", names) +
                           (count > names.Count
                               ? $" … ({count} total)"
                               : "");
                return count == 0 ? "None" : $"{count} item(s)";
            }
            default:
                return null;
        }
    }

    // ---------- universal catalogue parsing ----------

    /// <summary>
    /// Keep the catalogue parts of a detect reply. Only replies that
    /// carry a universal object replace the snapshot, so an apply or
    /// diagnostics answer can never wipe the catalogue.
    /// </summary>
    private static void CaptureDetectExtras(JsonElement reply)
    {
        if (reply.ValueKind != JsonValueKind.Object ||
            !reply.TryGetProperty("universal", out var universal) ||
            universal.ValueKind != JsonValueKind.Object)
            return;

        double? ramTotalGb = null;
        if (reply.TryGetProperty("ram", out var ram) &&
            ram.ValueKind == JsonValueKind.Array)
        {
            double totalMb = 0;
            var modules = 0;
            foreach (var module in ram.EnumerateArray())
            {
                if (++modules > 64) break;
                if (GetNumber(module, "capacityMb") is { } mb &&
                    mb is > 0 and <= 1024 * 1024)
                    totalMb += mb;
            }
            if (totalMb > 0) ramTotalGb = Math.Round(totalMb / 1024);
        }

        string? vid = null, pid = null;
        if (reply.TryGetProperty("drivers", out var drivers) &&
            drivers.ValueKind == JsonValueKind.Array)
            foreach (var driver in drivers.EnumerateArray())
            {
                // The verified, present controller is the one whose
                // USB ids describe this PC's motherboard cell. The
                // engine sends vid/pid as numbers; strings are also
                // accepted, normalised to 4-digit hex either way.
                if (GetString(driver, "state") == "VERIFIED" &&
                    GetBool(driver, "present") &&
                    GetUsbId(driver, "vid") is { } v &&
                    GetUsbId(driver, "pid") is { } p)
                {
                    vid = v;
                    pid = p;
                    break;
                }
            }

        // A capabilities reply carries the catalogue but no RAM or
        // driver rows; it must not wipe what the last detect
        // reported. Only fields actually present replace values.
        var previous = LastDetectExtras;
        LastDetectExtras = new DetectExtras
        {
            BoardProfiles = ParseBoardProfiles(universal),
            Adapters = ParseAdapters(universal),
            RamTotalGb = ramTotalGb ?? previous.RamTotalGb,
            ControllerVid = vid ?? previous.ControllerVid,
            ControllerPid = pid ?? previous.ControllerPid
        };
    }

    public static List<BoardProfileInfo> ParseBoardProfiles(JsonElement universal)
    {
        var profiles = new List<BoardProfileInfo>();
        if (!universal.TryGetProperty("boardProfiles", out var list) ||
            list.ValueKind != JsonValueKind.Array)
            return profiles;
        foreach (var entry in list.EnumerateArray())
        {
            if (profiles.Count >= 1024) break;
            var model = GetString(entry, "model");
            if (string.IsNullOrEmpty(model)) continue;
            profiles.Add(new BoardProfileInfo
            {
                Id = GetString(entry, "id") ?? model,
                Manufacturer = GetString(entry, "manufacturer") ?? "",
                Model = model,
                ControllerType = GetString(entry, "controllerType") ?? "",
                ArgbHeaders = GetInt(entry, "argbHeaders"),
                Rgb12vHeaders = GetInt(entry, "rgb12vHeaders"),
                OnboardZones = GetInt(entry, "onboardZones"),
                Protocol = GetString(entry, "protocol") ?? "",
                Status = GetString(entry, "status") ?? "NOT VERIFIED",
                Controllable = GetBool(entry, "controllable"),
                PhysicalTestVerified = GetBool(entry, "physicalTestVerified"),
                Note = GetString(entry, "note") ?? ""
            });
        }
        return profiles;
    }

    public static List<AdapterInfo> ParseAdapters(JsonElement universal)
    {
        var adapters = new List<AdapterInfo>();
        if (!universal.TryGetProperty("adapters", out var list) ||
            list.ValueKind != JsonValueKind.Array)
            return adapters;
        foreach (var entry in list.EnumerateArray())
        {
            if (adapters.Count >= 1024) break;
            var vendor = GetString(entry, "vendor");
            if (string.IsNullOrEmpty(vendor)) continue;
            adapters.Add(new AdapterInfo
            {
                Id = GetString(entry, "id") ?? vendor,
                Vendor = vendor,
                Ecosystem = GetString(entry, "ecosystem") ?? "",
                Status = GetString(entry, "status") ?? "NOT VERIFIED",
                Detection = GetBool(entry, "detection"),
                Controllable = GetBool(entry, "controllable"),
                Protocol = GetString(entry, "protocol") ?? "",
                Note = GetString(entry, "note") ?? ""
            });
        }
        return adapters;
    }

    /// <summary>
    /// USB id from a number (the engine's shape) or a hex string,
    /// normalised to 4-digit uppercase hex. Zero/absent/invalid
    /// is null: a catalogue identity is never invented.
    /// </summary>
    public static string? GetUsbId(JsonElement e, string name)
    {
        if (e.ValueKind != JsonValueKind.Object ||
            !e.TryGetProperty(name, out var v))
            return null;
        if (v.ValueKind == JsonValueKind.Number &&
            v.TryGetInt32(out var number))
            return number is > 0 and <= 0xFFFF
                ? number.ToString("X4",
                    System.Globalization.CultureInfo.InvariantCulture)
                : null;
        return v.ValueKind == JsonValueKind.String
            ? SafetyGate.NormalizeUsbId(v.GetString())
            : null;
    }

    private static bool GetBool(JsonElement e, string name) =>
        e.ValueKind == JsonValueKind.Object &&
        e.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.True;

    private static string? GetString(JsonElement e, string name) =>
        e.ValueKind == JsonValueKind.Object &&
        e.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.String
            ? v.GetString()
            : null;

    private static double? GetNumber(JsonElement e, string name) =>
        e.ValueKind == JsonValueKind.Object &&
        e.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.Number &&
        v.TryGetDouble(out var n) && double.IsFinite(n)
            ? n
            : null;

    private static int? GetInt(JsonElement e, string name) =>
        GetNumber(e, name) is { } n ? (int)Math.Round(n) : null;

    private void StopChild()
    {
        try { if (!_proc.HasExited) _proc.Kill(entireProcessTree: false); }
        catch { /* already gone */ }
    }

    public async ValueTask DisposeAsync()
    {
        // Idempotent, clean handle release: repeated shutdown is a
        // no-op, and only this session's handles are closed, so no
        // orphan engine process or leaked handle survives shutdown.
        if (Interlocked.Exchange(ref _disposed, 1) == 1) return;
        if (Current == this) Current = null;
        try { _stdin.Close(); } catch { /* ignore */ }
        try
        {
            if (!_proc.HasExited)
            {
                using var cts = new CancellationTokenSource(2000);
                try { await _proc.WaitForExitAsync(cts.Token); }
                catch (OperationCanceledException) { StopChild(); }
            }
        }
        catch { /* ignore */ }
        try { _stdout.Dispose(); } catch { /* ignore */ }
        try { _proc.StandardError.Dispose(); } catch { /* ignore */ }
        _proc.Dispose();
        _gate.Dispose();
    }
}
