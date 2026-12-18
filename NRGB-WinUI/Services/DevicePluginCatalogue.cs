using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

// Device plugin catalogue (Stage 1, clean-room, our own design).
//
// Builds plugin-model devices from one engine detect report:
//   * only devices the engine reported present are listed - there
//     is no hardcoded device count and no catalogue row is ever
//     presented as a connected device;
//   * the one physically verified controller (ASUS TUF GAMING
//     B850M-E WIFI, USB HID 0B05:19AF) becomes a VERIFIED plugin
//     whose LED layout comes from the engine-reported headers;
//   * everything else keeps its honest label (DETECTED ONLY /
//     PENDING CAPTURE / BLOCKED / NOT VERIFIED), offers no
//     settings, has no invented LED layout, and refuses to render.
// When the backend is unavailable the catalogue is empty and says
// so plainly, instead of showing stale or invented detection.

/// <summary>The verified ASUS motherboard headers as a plugin.
/// Identity is re-checked against the detect report at Initialize;
/// Render only validates a frame - hardware writes still go
/// through the existing gated Apply path, unchanged.</summary>
public sealed class AsusHeaderPlugin : IDevicePlugin
{
    private readonly IReadOnlyList<string> _channels;

    public AsusHeaderPlugin(DetectResult detect)
    {
        var headers = detect.Headers
            .Where(h => h.Controllable &&
                        SafetyGate.IsVerifiedChannelName(h.Key) &&
                        !SafetyGate.IsBlockedZone(h.Key))
            .ToList();
        // Fall back to the authorised channel list only when the
        // engine reported no header rows; either way these are
        // engine-reported channels, never a hardcoded set.
        _channels = headers.Count > 0
            ? headers.Select(h => h.Key).ToList()
            : CapabilityModel.EnabledChannels(detect).ToList();

        var positions = new List<LedPosition>();
        var width = 0;
        for (var row = 0; row < _channels.Count; row++)
        {
            var header = headers.FirstOrDefault(
                h => h.Key == _channels[row]);
            // One point per zone when the engine did not report a
            // configured LED count: zone-level truth, not an
            // invented strip length.
            var leds = header?.ConfiguredLeds is { } configured &&
                       configured > 0
                ? configured
                : 1;
            if (header?.MaxLeds is { } max && leds > max) leds = max;
            width = Math.Max(width, leds);
            for (var x = 0; x < leds; x++)
                positions.Add(new LedPosition(
                    positions.Count, x, row, _channels[row]));
        }

        Identity = new PluginIdentity(
            PluginId: $"asus:{SafetyGate.VerifiedVid}:{SafetyGate.VerifiedPid}",
            DisplayName: string.IsNullOrWhiteSpace(detect.MotherboardName)
                ? "ASUS TUF GAMING B850M-E WIFI"
                : detect.MotherboardName.Trim(),
            Manufacturer: "ASUS",
            Category: DeviceCategory.Motherboard,
            Vid: SafetyGate.VerifiedVid,
            Pid: SafetyGate.VerifiedPid,
            Status: CapabilityStatus.Verified);
        CanvasSize = new PluginCanvasSize(width, _channels.Count);
        LedPositions = positions;
        Settings = new PluginSettings(new[]
        {
            new PluginSettingDefinition(
                "colour", "Colour", PluginSettingKind.Colour,
                DefaultValue: "#ffffff"),
            new PluginSettingDefinition(
                "brightness", "Brightness", PluginSettingKind.Range,
                Minimum: 0, Maximum: 100, DefaultValue: "100"),
            new PluginSettingDefinition(
                "speed", "Speed", PluginSettingKind.Range,
                Minimum: 0, Maximum: 100, DefaultValue: "50")
        });
    }

    public PluginIdentity Identity { get; }
    public PluginCanvasSize CanvasSize { get; }
    public IReadOnlyList<LedPosition> LedPositions { get; }
    public PluginSettings Settings { get; }
    public bool IsInitialised { get; private set; }

    /// <summary>Authorised header channels, in layout row order.</summary>
    public IReadOnlyList<string> Channels => _channels;

    public PluginResult Initialize(PluginContext context)
    {
        if (!SafetyGate.HasVerifiedController(context.Detect))
        {
            IsInitialised = false;
            return PluginResult.Refused(
                "The exact verified controller (ASUS TUF GAMING " +
                "B850M-E WIFI, USB HID 0B05:19AF) was not reported " +
                "present and active, so nothing was sent.");
        }
        if (_channels.Count == 0)
        {
            IsInitialised = false;
            return PluginResult.Refused(
                "The engine reported no authorised ASUS header " +
                "channels, so nothing was sent.");
        }
        IsInitialised = true;
        return PluginResult.Success();
    }

    public PluginResult Render(PluginFrame frame) =>
        PluginFrameValidator.Validate(this, frame);

    public void Shutdown() => IsInitialised = false;
}

/// <summary>A present device with no verified write path. It is
/// listed honestly, offers no settings and no LED layout, and its
/// Render always refuses: zero-write by construction.</summary>
public sealed class DetectedOnlyPlugin : IDevicePlugin
{
    public DetectedOnlyPlugin(PluginIdentity identity)
    {
        // A VERIFIED label can never be carried by this class.
        Identity = identity.Status == CapabilityStatus.Verified
            ? identity with { Status = CapabilityStatus.DetectedOnly }
            : identity;
        Settings = new PluginSettings(
            Array.Empty<PluginSettingDefinition>());
    }

    public PluginIdentity Identity { get; }
    public PluginCanvasSize CanvasSize => new(0, 0);
    public IReadOnlyList<LedPosition> LedPositions =>
        Array.Empty<LedPosition>();
    public PluginSettings Settings { get; }
    public bool IsInitialised { get; private set; }

    public PluginResult Initialize(PluginContext context)
    {
        IsInitialised = true;
        return PluginResult.Success(
            $"{Identity.DisplayName} is {Identity.StatusLabel}; " +
            "detected only, no commands are sent.");
    }

    public PluginResult Render(PluginFrame frame) =>
        PluginResult.Refused(
            $"{Identity.DisplayName} is {Identity.StatusLabel}; " +
            "no commands are sent.");

    public void Shutdown() => IsInitialised = false;
}

/// <summary>One catalogue build: plugins, the shared canvas with
/// the verified device placed on it, and a plain-language summary.
/// BackendMessage is set when detection itself is unavailable.</summary>
public sealed record DevicePluginCatalogueResult(
    IReadOnlyList<IDevicePlugin> Plugins,
    LightingCanvas Canvas,
    string? BackendMessage)
{
    public int VerifiedCount =>
        Plugins.Count(p => p.Identity.Status ==
                           CapabilityStatus.Verified);
}

public static class DevicePluginCatalogue
{
    public static DevicePluginCatalogueResult Build(DetectResult? detect)
    {
        var empty = new LightingCanvas(0, 0);
        if (detect is null || detect.BackendUnavailable || !detect.Ok)
        {
            return new DevicePluginCatalogueResult(
                Array.Empty<IDevicePlugin>(), empty,
                detect?.Error ??
                "The Neuro Engine is unavailable, so no devices " +
                "are shown and lighting controls are disabled.");
        }

        var plugins = new List<IDevicePlugin>();
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        AsusHeaderPlugin? asus = null;
        if (SafetyGate.HasVerifiedController(detect))
        {
            asus = new AsusHeaderPlugin(detect);
            if (asus.Channels.Count > 0 && seen.Add(asus.Identity.PluginId))
                plugins.Add(asus);
            else
                asus = null;
        }

        foreach (var driver in detect.Drivers.Where(d => d.Present))
        {
            var vid = SafetyGate.NormalizeUsbId(driver.Vid);
            var pid = SafetyGate.NormalizeUsbId(driver.Pid);
            if (vid == SafetyGate.VerifiedVid &&
                pid == SafetyGate.VerifiedPid && asus is not null)
                continue; // already the verified plugin above
            var category = DeviceIdentifierMatcher.InferCategory(
                driver.Id, driver.Name);
            var status = StatusFor(
                DeviceIdentifierMatcher.ParseStatus(driver.State),
                category, driver.Name, vid);
            var id = $"driver:{vid ?? "unknown"}:{pid ?? "unknown"}:{driver.Id}";
            if (!seen.Add(id)) continue;
            plugins.Add(new DetectedOnlyPlugin(new PluginIdentity(
                id,
                string.IsNullOrWhiteSpace(driver.Name)
                    ? driver.Id : driver.Name.Trim(),
                DeviceIdentifierMatcher.InferManufacturer(
                    driver.Name, vid),
                category, vid, pid, status)));
        }

        foreach (var device in detect.Devices.Where(d => d.Present))
        {
            if (asus is not null &&
                !string.IsNullOrWhiteSpace(detect.MotherboardModel) &&
                string.Equals(device.Name, detect.MotherboardModel,
                    StringComparison.OrdinalIgnoreCase))
                continue; // the verified motherboard, already listed
            var category = CategoryFromEngine(device);
            var status = StatusFor(
                DeviceIdentifierMatcher.ParseStatus(
                    string.IsNullOrWhiteSpace(device.Status)
                        ? device.Detail : device.Status),
                category, device.Name);
            var id = $"device:{device.Category}:{device.Name}";
            if (!seen.Add(id)) continue;
            plugins.Add(new DetectedOnlyPlugin(new PluginIdentity(
                id, device.Name.Trim(),
                DeviceIdentifierMatcher.InferManufacturer(
                    device.Name, null),
                category, null, null, status)));
        }

        // Canvas sized to the placed (verified) device only;
        // detected-only devices are never given invented cells.
        var canvas = asus is null
            ? empty
            : new LightingCanvas(
                asus.CanvasSize.Width, asus.CanvasSize.Height);
        if (asus is not null)
            canvas.Place(asus, new CanvasPlacement(
                asus.Identity.PluginId, 0, 0));

        return new DevicePluginCatalogueResult(plugins, canvas, null);
    }

    /// <summary>Honest status: RAM/GPU are BLOCKED, the known
    /// pending-capture peripherals stay PENDING CAPTURE, and a
    /// VERIFIED word on anything but the exact verified controller
    /// is downgraded to DETECTED ONLY.</summary>
    private static CapabilityStatus StatusFor(
        CapabilityStatus parsed, DeviceCategory category, string name,
        string? vid = null)
    {
        if (category == DeviceCategory.Ram ||
            name.Contains("GPU", StringComparison.OrdinalIgnoreCase) ||
            name.Contains("GeForce", StringComparison.OrdinalIgnoreCase) ||
            name.Contains("Radeon", StringComparison.OrdinalIgnoreCase))
            return CapabilityStatus.Blocked;
        if (name.Contains("MS68", StringComparison.OrdinalIgnoreCase) ||
            name.Contains("Model O", StringComparison.OrdinalIgnoreCase) ||
            vid == "1532")
            return CapabilityStatus.PendingCapture;
        return parsed == CapabilityStatus.Verified
            ? CapabilityStatus.DetectedOnly
            : parsed;
    }

    /// <summary>Engine-reported category first; name inference only
    /// when the engine reported none.</summary>
    private static DeviceCategory CategoryFromEngine(NamedDevice device) =>
        (device.Category ?? "").Trim().ToLowerInvariant() switch
        {
            "motherboard" => DeviceCategory.Motherboard,
            "ram" => DeviceCategory.Ram,
            "keyboard" or "mouse" or "headset" or "mousepad" =>
                DeviceCategory.Peripheral,
            "gpu" => DeviceCategory.Controller,
            "fans" or "strips" or "argb" =>
                DeviceCategory.FansAndStrips,
            _ => DeviceIdentifierMatcher.InferCategory(
                null, device.Name)
        };
}
