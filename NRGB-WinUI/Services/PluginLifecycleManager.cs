using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

// Plugin lifecycle manager (Stage 1 expanded, clean-room, our own
// design). Subsystem lesson applied: device lifecycle is explicit
// and error-isolated. Each plugin is initialised against the live
// detect report, renders only validated frames, and is shut down
// in reverse order; one plugin failing never wedges the others,
// and every refusal is recorded with its reason instead of being
// reported as success. Background/service behaviour beyond this
// in-process manager was not observed in analysis and is NOT
// VERIFIED: no separate service is claimed or started here.

public enum PluginLifecycleState
{
    Registered,
    Initialised,
    Refused,
    Failed,
    ShutDown
}

public sealed record PluginLifecycleEntry(
    string PluginId,
    string DisplayName,
    string StatusLabel,
    PluginLifecycleState State,
    string? Message);

public sealed class PluginLifecycleManager
{
    private readonly List<IDevicePlugin> _plugins = new();
    private readonly Dictionary<string, PluginLifecycleEntry> _entries =
        new(StringComparer.Ordinal);
    private readonly object _gate = new();

    public IReadOnlyList<PluginLifecycleEntry> Entries
    {
        get
        {
            lock (_gate)
                return _plugins
                    .Select(p => _entries[p.Identity.PluginId])
                    .ToList();
        }
    }

    public PluginResult Register(IDevicePlugin plugin)
    {
        lock (_gate)
        {
            if (_entries.ContainsKey(plugin.Identity.PluginId))
                return PluginResult.Refused(
                    $"{plugin.Identity.DisplayName} is already " +
                    "registered.");
            _plugins.Add(plugin);
            _entries[plugin.Identity.PluginId] = Entry(
                plugin, PluginLifecycleState.Registered, null);
            return PluginResult.Success();
        }
    }

    /// <summary>Initialise every plugin against the same detect
    /// report. A refusal or exception is recorded per plugin and
    /// never stops the rest.</summary>
    public IReadOnlyList<PluginLifecycleEntry> InitializeAll(
        DetectResult detect)
    {
        lock (_gate)
        {
            foreach (var plugin in _plugins)
            {
                try
                {
                    var result = plugin.Initialize(
                        new PluginContext(detect));
                    _entries[plugin.Identity.PluginId] = Entry(
                        plugin,
                        result.Ok
                            ? PluginLifecycleState.Initialised
                            : PluginLifecycleState.Refused,
                        result.Message);
                }
                catch (Exception ex)
                {
                    _entries[plugin.Identity.PluginId] = Entry(
                        plugin, PluginLifecycleState.Failed,
                        ex.Message);
                }
            }
            return Entries;
        }
    }

    /// <summary>Render one validated frame per initialised,
    /// VERIFIED plugin. Detected-only plugins are skipped with
    /// their label recorded; they are never sent a frame and
    /// never counted as rendered.</summary>
    public IReadOnlyDictionary<string, PluginResult> RenderAll(
        IReadOnlyDictionary<string, PluginFrame> frames)
    {
        lock (_gate)
        {
            var results = new Dictionary<string, PluginResult>(
                StringComparer.Ordinal);
            foreach (var plugin in _plugins)
            {
                if (!frames.TryGetValue(
                        plugin.Identity.PluginId, out var frame))
                    continue;
                try
                {
                    results[plugin.Identity.PluginId] =
                        plugin.Render(frame);
                }
                catch (Exception ex)
                {
                    results[plugin.Identity.PluginId] =
                        PluginResult.Refused(ex.Message);
                    _entries[plugin.Identity.PluginId] = Entry(
                        plugin, PluginLifecycleState.Failed,
                        ex.Message);
                }
            }
            return results;
        }
    }

    /// <summary>Shut down in reverse registration order, isolating
    /// failures so every plugin gets its shutdown call.</summary>
    public void ShutdownAll()
    {
        lock (_gate)
        {
            for (var i = _plugins.Count - 1; i >= 0; i--)
            {
                var plugin = _plugins[i];
                try
                {
                    plugin.Shutdown();
                    _entries[plugin.Identity.PluginId] = Entry(
                        plugin, PluginLifecycleState.ShutDown, null);
                }
                catch (Exception ex)
                {
                    _entries[plugin.Identity.PluginId] = Entry(
                        plugin, PluginLifecycleState.Failed,
                        ex.Message);
                }
            }
        }
    }

    private static PluginLifecycleEntry Entry(
        IDevicePlugin plugin, PluginLifecycleState state,
        string? message) =>
        new(plugin.Identity.PluginId,
            plugin.Identity.DisplayName,
            plugin.Identity.StatusLabel,
            state, message);
}
