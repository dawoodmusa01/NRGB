using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Centralized Phase 1 / V1.2 Device Intelligence service.
/// Discovers, identifies, disambiguates, and caches hardware capability
/// records using the registered Phase 3 / V1.4 manufacturer adapters.
/// Cache is invalidated only on fresh detect or lifecycle events to
/// avoid excessive polling and duplicate discovery.
/// </summary>
public static class DeviceIntelligenceService
{
    private static readonly IManufacturerAdapter[] _adapters =
    {
        new AsusMotherboardAdapter(),
        new CorsairHardwareAdapter(),
        new GSkillRamAdapter(),
        new RazerPeripheralAdapter(),
        new GenericDeviceAdapter()
    };

    private static DetectResult? _cachedDetect;
    private static DevicePluginCatalogueResult? _lastCatalogue;

    /// <summary>Plugin-model catalogue from the last fresh detect:
    /// present devices only, verified ASUS headers placed on the
    /// shared canvas, everything else honestly labelled. Null
    /// before the first detect; BackendMessage explains an
    /// unavailable backend instead of showing invented devices.</summary>
    public static DevicePluginCatalogueResult? LastCatalogue
    {
        get { lock (_gate) return _lastCatalogue; }
    }
    private static IReadOnlyList<DeviceCapabilityRecord> _cachedRecords =
        Array.Empty<DeviceCapabilityRecord>();
    private static readonly object _gate = new();

    public static IReadOnlyList<IManufacturerAdapter> Adapters => _adapters;

    public static IManufacturerAdapter ResolveAdapter(DriverInfo driver) =>
        _adapters.First(a => a.CanHandle(driver));

    public static IManufacturerAdapter ResolveAdapter(NamedDevice device) =>
        _adapters.First(a => a.CanHandle(device));

    public static void InvalidateCache()
    {
        lock (_gate)
        {
            _cachedDetect = null;
            _cachedRecords = Array.Empty<DeviceCapabilityRecord>();
            _lastCatalogue = null;
        }
    }

    public static IReadOnlyList<DeviceCapabilityRecord> Discover(DetectResult? detect)
    {
        if (detect is null || detect.BackendUnavailable || !detect.Ok)
        {
            // Backend absent or detect failed: show nothing rather
            // than stale or invented detection. The catalogue
            // carries the plain-language reason.
            lock (_gate)
            {
                _cachedDetect = null;
                _cachedRecords = Array.Empty<DeviceCapabilityRecord>();
                _lastCatalogue = DevicePluginCatalogue.Build(detect);
            }
            return Array.Empty<DeviceCapabilityRecord>();
        }

        lock (_gate)
        {
            if (ReferenceEquals(_cachedDetect, detect) && _cachedRecords.Count > 0)
                return _cachedRecords;

            var records = new List<DeviceCapabilityRecord>();
            var seenNames = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
            var seenKeys = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

            foreach (var driver in detect.Drivers)
            {
                // Only actually connected devices are listed; a
                // catalogue/driver row for absent hardware is not
                // detection and is never shown as a device.
                if (!driver.Present) continue;
                var adapter = ResolveAdapter(driver);
                var disambiguated = DeviceIdentifierMatcher.DisambiguateModel(
                    driver.Name, seenNames);
                var record = adapter.BuildRecord(driver, disambiguated, detect);
                if (seenKeys.Add(record.DeviceId))
                    records.Add(record);
            }

            foreach (var dev in detect.Devices)
            {
                if (!dev.Present) continue;
                // Avoid duplicating a driver entry that already represents the exact motherboard.
                if (!string.IsNullOrWhiteSpace(detect.MotherboardModel) &&
                    string.Equals(dev.Name, detect.MotherboardModel, StringComparison.OrdinalIgnoreCase) &&
                    records.Any(r => r.Category == DeviceCategory.Motherboard &&
                                     r.Model.StartsWith(dev.Name, StringComparison.OrdinalIgnoreCase)))
                {
                    continue;
                }
                var adapter = ResolveAdapter(dev);
                var disambiguated = DeviceIdentifierMatcher.DisambiguateModel(
                    dev.Name, seenNames);
                var record = adapter.BuildRecordFromNamedDevice(dev, disambiguated, detect);
                if (seenKeys.Add(record.DeviceId))
                    records.Add(record);
            }

            _cachedDetect = detect;
            _cachedRecords = records;
            _lastCatalogue = DevicePluginCatalogue.Build(detect);
            return _cachedRecords;
        }
    }

    public static IReadOnlyList<DeviceCapabilityRecord> Filter(
        IReadOnlyList<DeviceCapabilityRecord> records,
        DeviceCategory? category = null,
        string? manufacturer = null)
    {
        IEnumerable<DeviceCapabilityRecord> query = records;
        if (category is { } cat)
            query = query.Where(r => r.Category == cat);
        if (!string.IsNullOrWhiteSpace(manufacturer) &&
            !string.Equals(manufacturer, "All", StringComparison.OrdinalIgnoreCase))
            query = query.Where(r => string.Equals(r.Manufacturer, manufacturer,
                StringComparison.OrdinalIgnoreCase));
        return query.ToList();
    }
}
