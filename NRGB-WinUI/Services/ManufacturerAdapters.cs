using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Unified manufacturer adapter contract (Phase 3).
/// Core application logic interacts only with this interface and
/// CrossBrandSyncEngine; brand-specific rules live inside adapters.
/// </summary>
public sealed record ApplyOutcome(bool Ok, bool Partial, string? Message);

public interface IManufacturerAdapter
{
    string AdapterId { get; }
    string BrandName { get; }
    IReadOnlyList<DeviceCategory> SupportedCategories { get; }

    bool CanHandle(DriverInfo driver);
    bool CanHandle(NamedDevice device);

    DeviceCapabilityRecord BuildRecord(
        DriverInfo driver,
        string disambiguatedModel,
        DetectResult? detect);

    DeviceCapabilityRecord BuildRecordFromNamedDevice(
        NamedDevice device,
        string disambiguatedModel,
        DetectResult? detect);

    IReadOnlyList<string> EnumerateZones(DeviceCapabilityRecord record);
    IReadOnlyList<string> EnumerateEffects(DeviceCapabilityRecord record, DetectResult? detect);
    string ConvertColour(string hex, AppState state);
    string? TryReadState(DeviceCapabilityRecord record, AppState state);
    Task<ApplyOutcome> ApplyStateAsync(
        DeviceCapabilityRecord record,
        IReadOnlyList<string> zones,
        CancellationToken ct = default);
    string GetDiagnostics(DeviceCapabilityRecord record);
}

/// <summary>
/// Conflict & exclusive controller ownership guard (Phase 3D).
/// Prevents two adapters from controlling the same physical controller
/// simultaneously and surfaces third-party software conflicts safely
/// without ever terminating another application.
/// </summary>
public static class ConflictGuard
{
    private static readonly Dictionary<string, string> _controllerOwners =
        new(StringComparer.OrdinalIgnoreCase);
    private static readonly object _gate = new();

    public static bool TryAcquireController(
        string? controllerKey, string adapterId, out string? conflictReason)
    {
        conflictReason = null;
        if (string.IsNullOrWhiteSpace(controllerKey)) return true;
        lock (_gate)
        {
            if (_controllerOwners.TryGetValue(controllerKey, out var existing) &&
                !string.Equals(existing, adapterId, StringComparison.OrdinalIgnoreCase))
            {
                conflictReason =
                    $"Controller \"{controllerKey}\" is already owned by adapter \"{existing}\". " +
                    "Two adapters cannot drive the same physical controller simultaneously.";
                return false;
            }
            _controllerOwners[controllerKey] = adapterId;
            return true;
        }
    }

    public static void ReleaseController(string? controllerKey, string adapterId)
    {
        if (string.IsNullOrWhiteSpace(controllerKey)) return;
        lock (_gate)
        {
            if (_controllerOwners.TryGetValue(controllerKey, out var existing) &&
                string.Equals(existing, adapterId, StringComparison.OrdinalIgnoreCase))
            {
                _controllerOwners.Remove(controllerKey);
            }
        }
    }

    public static void ResetAll()
    {
        lock (_gate) _controllerOwners.Clear();
    }

    public static string? DetectSoftwareConflict(DetectResult? detect)
    {
        if (detect is null || !detect.SafeMode) return null;
        return "Safe mode is active: another RGB control program may hold exclusive device ownership. " +
               "Close the conflicting lighting app and click Retry Detection; NRGB never terminates other software.";
    }
}

/// <summary>
/// ASUS motherboard RGB adapter. Only the physically verified
/// ASUS TUF GAMING B850M-E WIFI (USB HID 0B05:19AF) is authorised for writes;
/// all other ASUS boards remain DETECTED ONLY / COMPATIBLE (zero-write).
/// </summary>
public sealed class AsusMotherboardAdapter : IManufacturerAdapter
{
    public string AdapterId => "asus-motherboard";
    public string BrandName => "ASUS";
    public IReadOnlyList<DeviceCategory> SupportedCategories { get; } =
        new[] { DeviceCategory.Motherboard, DeviceCategory.FansAndStrips };

    public bool CanHandle(DriverInfo driver) =>
        string.Equals(DeviceIdentifierMatcher.InferManufacturer(driver.Name, driver.Vid),
            "ASUS", StringComparison.OrdinalIgnoreCase) ||
        (driver.Id ?? "").Contains("asus", StringComparison.OrdinalIgnoreCase);

    public bool CanHandle(NamedDevice device) =>
        string.Equals(DeviceIdentifierMatcher.InferManufacturer(device.Name, null),
            "ASUS", StringComparison.OrdinalIgnoreCase);

    public DeviceCapabilityRecord BuildRecord(
        DriverInfo driver, string disambiguatedModel, DetectResult? detect)
    {
        var vid = SafetyGate.NormalizeUsbId(driver.Vid);
        var pid = SafetyGate.NormalizeUsbId(driver.Pid);
        var verified = DeviceIdentifierMatcher.IsExactVerifiedAsusController(
            vid, pid, driver.State) && driver.Present && driver.Active;
        var status = verified
            ? CapabilityStatus.Verified
            : DeviceIdentifierMatcher.ParseStatus(driver.State);
        if (!verified && status == CapabilityStatus.Verified)
            status = CapabilityStatus.DetectedOnly;

        var safeZones = driver.Zones
            .Where(z => !SafetyGate.IsBlockedZone(z))
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .ToList();
        var effects = verified && detect is not null
            ? detect.Effects.ToList()
            : Array.Empty<string>().ToList();

        return new DeviceCapabilityRecord(
            DeviceId: $"asus:{vid ?? "0000"}:{pid ?? "0000"}:{driver.Id}",
            Manufacturer: "ASUS",
            Model: disambiguatedModel,
            HardwareRevision: "USB HID",
            Category: DeviceCategory.Motherboard,
            InterfaceType: "USB HID",
            DetectionMethod: "HID VID/PID + Engine Detect",
            Vid: vid,
            Pid: pid,
            SupportedZones: safeZones,
            SupportedEffects: effects,
            ColourFormat: "#RRGGBB",
            SupportsBrightness: verified,
            SupportsSpeed: verified,
            SupportsDirection: verified,
            SafeReadSupported: false,
            SafeWriteSupported: verified && safeZones.Count > 0,
            ProtocolVersion: verified ? "ASUS Aura USB HID (0B05:19AF)" : "Unverified",
            Status: status,
            ConfidenceScore: verified ? 1.0 : (vid is not null ? 0.85 : 0.5),
            VerificationEvidence: verified
                ? "Physically verified on ASUS TUF GAMING B850M-E WIFI (0B05:19AF)."
                : "Not the verified 0B05:19AF controller; zero-write.",
            Limitations: verified
                ? "Third ARGB header unverified; 12V/fan/pump zones blocked."
                : "Requires per-board hardware capture before enabling writes.",
            AdapterId: AdapterId,
            Present: driver.Present,
            Active: driver.Active,
            ControllerKey: vid is not null && pid is not null ? $"usb:{vid}:{pid}" : driver.Id);
    }

    public DeviceCapabilityRecord BuildRecordFromNamedDevice(
        NamedDevice device, string disambiguatedModel, DetectResult? detect)
    {
        var isVerifiedMb = detect is not null &&
            string.Equals(device.Name, detect.MotherboardModel, StringComparison.OrdinalIgnoreCase) &&
            SafetyGate.HasVerifiedController(detect);
        var zones = isVerifiedMb
            ? (detect?.ControllableChannels ?? new List<string>()).ToList()
            : new List<string>();
        return new DeviceCapabilityRecord(
            DeviceId: $"asus:device:{disambiguatedModel}",
            Manufacturer: "ASUS",
            Model: disambiguatedModel,
            HardwareRevision: "Motherboard",
            Category: DeviceCategory.Motherboard,
            InterfaceType: "USB HID",
            DetectionMethod: "Engine Device Enumeration",
            Vid: isVerifiedMb ? SafetyGate.VerifiedVid : null,
            Pid: isVerifiedMb ? SafetyGate.VerifiedPid : null,
            SupportedZones: zones,
            SupportedEffects: isVerifiedMb ? (detect?.Effects ?? new List<string>()) : Array.Empty<string>(),
            ColourFormat: "#RRGGBB",
            SupportsBrightness: isVerifiedMb,
            SupportsSpeed: isVerifiedMb,
            SupportsDirection: isVerifiedMb,
            SafeReadSupported: false,
            SafeWriteSupported: isVerifiedMb,
            ProtocolVersion: isVerifiedMb ? "ASUS USB HID (0B05:19AF)" : "Detection-only",
            Status: isVerifiedMb ? CapabilityStatus.Verified : CapabilityStatus.DetectedOnly,
            ConfidenceScore: isVerifiedMb ? 1.0 : 0.7,
            VerificationEvidence: isVerifiedMb ? "Verified via 0B05:19AF controller." : device.Detail,
            Limitations: isVerifiedMb ? "Verified for onboard + reported ARGB headers." : "Detected only; zero-write.",
            AdapterId: AdapterId,
            Present: device.Present,
            Active: isVerifiedMb,
            ControllerKey: isVerifiedMb ? $"usb:{SafetyGate.VerifiedVid}:{SafetyGate.VerifiedPid}" : null);
    }

    public IReadOnlyList<string> EnumerateZones(DeviceCapabilityRecord record) => record.SupportedZones;

    public IReadOnlyList<string> EnumerateEffects(DeviceCapabilityRecord record, DetectResult? detect) =>
        record.CanControl && detect is not null ? detect.Effects : Array.Empty<string>();

    public string ConvertColour(string hex, AppState state) => ColourEngine.ApplyHex(hex, state);

    public string? TryReadState(DeviceCapabilityRecord record, AppState state) =>
        record.CanControl && state.Snapshot is not null
            ? $"{state.Snapshot.Effect} {state.Snapshot.Color}"
            : null;

    public async Task<ApplyOutcome> ApplyStateAsync(
        DeviceCapabilityRecord record, IReadOnlyList<string> zones, CancellationToken ct = default)
    {
        if (!record.CanControl)
            return new ApplyOutcome(false, false, record.ControlExplanation);
        if (!ConflictGuard.TryAcquireController(record.ControllerKey, AdapterId, out var conflict))
            return new ApplyOutcome(false, false, conflict ?? "Controller conflict.");
        try
        {
            await AppController.ApplyAsync(
                OwnerOperationContext.None, zones.ToArray());
            return new ApplyOutcome(App.State.LastApplyOk ?? false, false, App.State.LastApplyMessage);
        }
        finally
        {
            ConflictGuard.ReleaseController(record.ControllerKey, AdapterId);
        }
    }

    public string GetDiagnostics(DeviceCapabilityRecord record) =>
        $"{record.Manufacturer} {record.Model} | {record.StatusBadge} | Zones: {record.SupportedZones.Count} | Adapter: {AdapterId}";
}

/// <summary>
/// Corsair RGB hardware adapter (controllers, fans, peripherals).
/// Reports Corsair hardware capabilities honestly; zero-write until
/// a specific product ID is separately verified on physical hardware.
/// </summary>
public sealed class CorsairHardwareAdapter : IManufacturerAdapter
{
    public string AdapterId => "corsair-hardware";
    public string BrandName => "Corsair";
    public IReadOnlyList<DeviceCategory> SupportedCategories { get; } =
        new[] { DeviceCategory.Controller, DeviceCategory.FansAndStrips, DeviceCategory.Ram, DeviceCategory.Peripheral };

    public bool CanHandle(DriverInfo driver) =>
        string.Equals(DeviceIdentifierMatcher.InferManufacturer(driver.Name, driver.Vid),
            "Corsair", StringComparison.OrdinalIgnoreCase);

    public bool CanHandle(NamedDevice device) =>
        string.Equals(DeviceIdentifierMatcher.InferManufacturer(device.Name, null),
            "Corsair", StringComparison.OrdinalIgnoreCase);

    public DeviceCapabilityRecord BuildRecord(
        DriverInfo driver, string disambiguatedModel, DetectResult? detect)
    {
        var vid = SafetyGate.NormalizeUsbId(driver.Vid);
        var pid = SafetyGate.NormalizeUsbId(driver.Pid);
        var category = DeviceIdentifierMatcher.InferCategory(driver.Id, driver.Name);
        var status = category == DeviceCategory.Ram
            ? CapabilityStatus.Blocked
            : CapabilityStatus.NotVerified;

        return new DeviceCapabilityRecord(
            DeviceId: $"corsair:{vid ?? "1B1C"}:{pid ?? "0000"}:{driver.Id}",
            Manufacturer: "Corsair",
            Model: disambiguatedModel,
            HardwareRevision: "USB/Controller",
            Category: category,
            InterfaceType: category == DeviceCategory.Ram ? "SMBus/SPD" : "USB HID",
            DetectionMethod: "Hardware ID Enumeration",
            Vid: vid ?? "1B1C",
            Pid: pid,
            SupportedZones: Array.Empty<string>(),
            SupportedEffects: Array.Empty<string>(),
            ColourFormat: "#RRGGBB",
            SupportsBrightness: false,
            SupportsSpeed: false,
            SupportsDirection: false,
            SafeReadSupported: false,
            SafeWriteSupported: false,
            ProtocolVersion: "Not verified",
            Status: status,
            ConfidenceScore: pid is not null ? 0.8 : 0.5,
            VerificationEvidence: "No Corsair device has been physically verified in this build.",
            Limitations: category == DeviceCategory.Ram
                ? "RAM/SPD writes are permanently disabled for hardware safety."
                : "Requires per-device protocol verification before enabling writes.",
            AdapterId: AdapterId,
            Present: driver.Present,
            Active: false,
            ControllerKey: vid is not null && pid is not null ? $"usb:{vid}:{pid}" : null);
    }

    public DeviceCapabilityRecord BuildRecordFromNamedDevice(
        NamedDevice device, string disambiguatedModel, DetectResult? detect)
    {
        var category = DeviceIdentifierMatcher.InferCategory(null, device.Name);
        return new DeviceCapabilityRecord(
            DeviceId: $"corsair:device:{disambiguatedModel}",
            Manufacturer: "Corsair",
            Model: disambiguatedModel,
            HardwareRevision: "Detected",
            Category: category,
            InterfaceType: category == DeviceCategory.Ram ? "SMBus/SPD" : "USB HID",
            DetectionMethod: "Engine Device Enumeration",
            Vid: "1B1C",
            Pid: null,
            SupportedZones: Array.Empty<string>(),
            SupportedEffects: Array.Empty<string>(),
            ColourFormat: "#RRGGBB",
            SupportsBrightness: false,
            SupportsSpeed: false,
            SupportsDirection: false,
            SafeReadSupported: false,
            SafeWriteSupported: false,
            ProtocolVersion: "Not verified",
            Status: category == DeviceCategory.Ram ? CapabilityStatus.Blocked : CapabilityStatus.DetectedOnly,
            ConfidenceScore: 0.65,
            VerificationEvidence: device.Detail,
            Limitations: "Zero-write until physically verified.",
            AdapterId: AdapterId,
            Present: device.Present,
            Active: false);
    }

    public IReadOnlyList<string> EnumerateZones(DeviceCapabilityRecord record) => Array.Empty<string>();
    public IReadOnlyList<string> EnumerateEffects(DeviceCapabilityRecord record, DetectResult? detect) => Array.Empty<string>();
    public string ConvertColour(string hex, AppState state) => ColourEngine.ApplyHex(hex, state);
    public string? TryReadState(DeviceCapabilityRecord record, AppState state) => null;

    public Task<ApplyOutcome> ApplyStateAsync(
        DeviceCapabilityRecord record, IReadOnlyList<string> zones, CancellationToken ct = default) =>
        Task.FromResult(new ApplyOutcome(false, false,
            $"{record.Manufacturer} {record.Model}: {record.ControlExplanation}"));

    public string GetDiagnostics(DeviceCapabilityRecord record) =>
        $"{record.Manufacturer} {record.Model} | {record.StatusBadge} | Zero-write enforced | Adapter: {AdapterId}";
}


/// <summary>
/// Razer mouse/keyboard scaffold (owner order 2026-12-17: build the
/// driver structure now, capture later on friends' Razer mice).
/// Identity/detection only: catalogue VID/PID (1532:xxxx) naming,
/// status always PENDING CAPTURE, no zones, no effects, no packets,
/// zero writes. Enabling control requires a protocol capture
/// verified on real Razer hardware first; nothing here guesses a
/// packet or a write path.
/// </summary>
public sealed class RazerPeripheralAdapter : IManufacturerAdapter
{
    public string AdapterId => "razer-pending-capture";
    public string BrandName => "Razer";
    public IReadOnlyList<DeviceCategory> SupportedCategories { get; } =
        new[] { DeviceCategory.Peripheral };

    public bool CanHandle(DriverInfo driver) =>
        string.Equals(DeviceIdentifierMatcher.InferManufacturer(driver.Name, driver.Vid),
            "Razer", StringComparison.OrdinalIgnoreCase);

    public bool CanHandle(NamedDevice device) =>
        string.Equals(DeviceIdentifierMatcher.InferManufacturer(device.Name, null),
            "Razer", StringComparison.OrdinalIgnoreCase);

    public DeviceCapabilityRecord BuildRecord(
        DriverInfo driver, string disambiguatedModel, DetectResult? detect)
    {
        var vid = SafetyGate.NormalizeUsbId(driver.Vid) ?? "1532";
        var pid = SafetyGate.NormalizeUsbId(driver.Pid);
        return new DeviceCapabilityRecord(
            DeviceId: $"razer:{vid}:{pid ?? "0000"}:{driver.Id}",
            Manufacturer: "Razer",
            Model: disambiguatedModel,
            HardwareRevision: "Detected",
            Category: DeviceCategory.Peripheral,
            InterfaceType: "USB HID",
            DetectionMethod: "Catalogue VID/PID Identity",
            Vid: vid,
            Pid: pid,
            SupportedZones: Array.Empty<string>(),
            SupportedEffects: Array.Empty<string>(),
            ColourFormat: "#RRGGBB",
            SupportsBrightness: false,
            SupportsSpeed: false,
            SupportsDirection: false,
            SafeReadSupported: false,
            SafeWriteSupported: false,
            ProtocolVersion: "Pending capture",
            Status: CapabilityStatus.PendingCapture,
            ConfidenceScore: pid is not null ? 0.8 : 0.55,
            VerificationEvidence: string.IsNullOrWhiteSpace(driver.Note)
                ? "Catalogue VID/PID identity only; protocol not captured yet."
                : driver.Note,
            Limitations: "PENDING CAPTURE: detection/identity only, zero-write. " +
                "No commands are sent; control is enabled only after a " +
                "capture is verified on real Razer hardware.",
            AdapterId: AdapterId,
            Present: driver.Present,
            Active: false);
    }

    public DeviceCapabilityRecord BuildRecordFromNamedDevice(
        NamedDevice device, string disambiguatedModel, DetectResult? detect) =>
        new(
            DeviceId: $"razer:device:{disambiguatedModel}",
            Manufacturer: "Razer",
            Model: disambiguatedModel,
            HardwareRevision: "Detected",
            Category: DeviceCategory.Peripheral,
            InterfaceType: "USB HID",
            DetectionMethod: "Engine Device Enumeration",
            Vid: "1532",
            Pid: null,
            SupportedZones: Array.Empty<string>(),
            SupportedEffects: Array.Empty<string>(),
            ColourFormat: "#RRGGBB",
            SupportsBrightness: false,
            SupportsSpeed: false,
            SupportsDirection: false,
            SafeReadSupported: false,
            SafeWriteSupported: false,
            ProtocolVersion: "Pending capture",
            Status: CapabilityStatus.PendingCapture,
            ConfidenceScore: 0.65,
            VerificationEvidence: device.Detail,
            Limitations: "PENDING CAPTURE: detection/identity only, zero-write. " +
                "No commands are sent; control is enabled only after a " +
                "capture is verified on real Razer hardware.",
            AdapterId: AdapterId,
            Present: device.Present,
            Active: false);

    public IReadOnlyList<string> EnumerateZones(DeviceCapabilityRecord record) => Array.Empty<string>();
    public IReadOnlyList<string> EnumerateEffects(DeviceCapabilityRecord record, DetectResult? detect) => Array.Empty<string>();
    public string ConvertColour(string hex, AppState state) => ColourEngine.ApplyHex(hex, state);
    public string? TryReadState(DeviceCapabilityRecord record, AppState state) => null;

    public Task<ApplyOutcome> ApplyStateAsync(
        DeviceCapabilityRecord record, IReadOnlyList<string> zones, CancellationToken ct = default) =>
        Task.FromResult(new ApplyOutcome(false, false,
            $"{record.Manufacturer} {record.Model} is PENDING CAPTURE: " +
            "detected only, no commands are sent to it."));

    public string GetDiagnostics(DeviceCapabilityRecord record) =>
        $"{record.Manufacturer} {record.Model} | PENDING CAPTURE | Zero-write enforced | Adapter: {AdapterId}";
}

/// <summary>
/// G.SKILL RAM RGB adapter — strictly detection-only; RAM/SPD writes
/// remain permanently blocked for safety (SafetyGate.RamSpdWritesEnabled == false).
/// </summary>
public sealed class GSkillRamAdapter : IManufacturerAdapter
{
    public string AdapterId => "gskill-ram";
    public string BrandName => "G.SKILL";
    public IReadOnlyList<DeviceCategory> SupportedCategories { get; } =
        new[] { DeviceCategory.Ram };

    public bool CanHandle(DriverInfo driver) =>
        string.Equals(DeviceIdentifierMatcher.InferManufacturer(driver.Name, driver.Vid),
            "G.SKILL", StringComparison.OrdinalIgnoreCase) ||
        DeviceIdentifierMatcher.InferCategory(driver.Id, driver.Name) == DeviceCategory.Ram;

    public bool CanHandle(NamedDevice device) =>
        string.Equals(DeviceIdentifierMatcher.InferManufacturer(device.Name, null),
            "G.SKILL", StringComparison.OrdinalIgnoreCase) ||
        DeviceIdentifierMatcher.InferCategory(null, device.Name) == DeviceCategory.Ram;

    public DeviceCapabilityRecord BuildRecord(
        DriverInfo driver, string disambiguatedModel, DetectResult? detect) =>
        BuildRamRecord($"gskill:{driver.Id}", disambiguatedModel, driver.Present, driver.Note);

    public DeviceCapabilityRecord BuildRecordFromNamedDevice(
        NamedDevice device, string disambiguatedModel, DetectResult? detect) =>
        BuildRamRecord($"gskill:device:{disambiguatedModel}", disambiguatedModel, device.Present, device.Detail);

    private DeviceCapabilityRecord BuildRamRecord(
        string id, string model, bool present, string? detail) =>
        new(
            DeviceId: id,
            Manufacturer: model.Contains("G.SKILL", StringComparison.OrdinalIgnoreCase) ||
                          model.Contains("Trident", StringComparison.OrdinalIgnoreCase)
                ? "G.SKILL" : DeviceIdentifierMatcher.InferManufacturer(model, null),
            Model: model,
            HardwareRevision: "DDR/SPD",
            Category: DeviceCategory.Ram,
            InterfaceType: "SMBus/SPD",
            DetectionMethod: "Memory Inventory",
            Vid: null,
            Pid: null,
            SupportedZones: Array.Empty<string>(),
            SupportedEffects: Array.Empty<string>(),
            ColourFormat: "#RRGGBB",
            SupportsBrightness: false,
            SupportsSpeed: false,
            SupportsDirection: false,
            SafeReadSupported: false,
            SafeWriteSupported: false,
            ProtocolVersion: "Blocked (Safety)",
            Status: CapabilityStatus.Blocked,
            ConfidenceScore: 0.9,
            VerificationEvidence: string.IsNullOrWhiteSpace(detail)
                ? "Detected via memory inventory." : detail,
            Limitations: "RAM/SPD writes are disabled for safety; zero-write enforced.",
            AdapterId: AdapterId,
            Present: present,
            Active: false);

    public IReadOnlyList<string> EnumerateZones(DeviceCapabilityRecord record) => Array.Empty<string>();
    public IReadOnlyList<string> EnumerateEffects(DeviceCapabilityRecord record, DetectResult? detect) => Array.Empty<string>();
    public string ConvertColour(string hex, AppState state) => ColourEngine.ApplyHex(hex, state);
    public string? TryReadState(DeviceCapabilityRecord record, AppState state) => null;

    public Task<ApplyOutcome> ApplyStateAsync(
        DeviceCapabilityRecord record, IReadOnlyList<string> zones, CancellationToken ct = default) =>
        Task.FromResult(new ApplyOutcome(false, false,
            "RAM lighting writes are disabled for safety (zero-write)."));

    public string GetDiagnostics(DeviceCapabilityRecord record) =>
        $"{record.Manufacturer} {record.Model} | BLOCKED (RAM/SPD safety) | Adapter: {AdapterId}";
}

/// <summary>
/// Catch-all peripheral & unverified controller adapter (e.g., MS68, Model O, GPU, ASRock).
/// Enforces PENDING CAPTURE / BLOCKED / DETECTED ONLY zero-write rules.
/// </summary>
public sealed class GenericDeviceAdapter : IManufacturerAdapter
{
    public string AdapterId => "generic-readonly";
    public string BrandName => "Multi-Vendor";
    public IReadOnlyList<DeviceCategory> SupportedCategories { get; } =
        new[] { DeviceCategory.Peripheral, DeviceCategory.Controller, DeviceCategory.Motherboard, DeviceCategory.FansAndStrips };

    public bool CanHandle(DriverInfo driver) => true;
    public bool CanHandle(NamedDevice device) => true;

    public DeviceCapabilityRecord BuildRecord(
        DriverInfo driver, string disambiguatedModel, DetectResult? detect)
    {
        var vid = SafetyGate.NormalizeUsbId(driver.Vid);
        var pid = SafetyGate.NormalizeUsbId(driver.Pid);
        var category = DeviceIdentifierMatcher.InferCategory(driver.Id, driver.Name);
        var mfr = DeviceIdentifierMatcher.InferManufacturer(driver.Name, vid);
        var status = DeviceIdentifierMatcher.ParseStatus(driver.State);
        if (status == CapabilityStatus.Verified)
            status = CapabilityStatus.DetectedOnly; // Non-ASUS adapters never inherit Verified silently.
        if (SafetyGate.IsBlockedZone(driver.Id) || category == DeviceCategory.Ram ||
            (driver.Id ?? "").Equals("gpu", StringComparison.OrdinalIgnoreCase))
            status = CapabilityStatus.Blocked;

        return new DeviceCapabilityRecord(
            DeviceId: $"generic:{vid ?? "0000"}:{pid ?? "0000"}:{driver.Id}",
            Manufacturer: mfr,
            Model: disambiguatedModel,
            HardwareRevision: "Detected",
            Category: category,
            InterfaceType: category == DeviceCategory.Controller && mfr is "NVIDIA" or "AMD"
                ? "PCIe/Display" : "USB HID",
            DetectionMethod: "Hardware Enumeration",
            Vid: vid,
            Pid: pid,
            SupportedZones: Array.Empty<string>(),
            SupportedEffects: Array.Empty<string>(),
            ColourFormat: "#RRGGBB",
            SupportsBrightness: false,
            SupportsSpeed: false,
            SupportsDirection: false,
            SafeReadSupported: false,
            SafeWriteSupported: false,
            ProtocolVersion: status == CapabilityStatus.PendingCapture ? "Pending capture" : "Not verified",
            Status: status,
            ConfidenceScore: vid is not null ? 0.8 : 0.55,
            VerificationEvidence: driver.Note,
            Limitations: status == CapabilityStatus.PendingCapture
                ? "Awaiting hardware protocol capture — zero-write."
                : "Detected only — zero-write enforced.",
            AdapterId: AdapterId,
            Present: driver.Present,
            Active: false);
    }

    public DeviceCapabilityRecord BuildRecordFromNamedDevice(
        NamedDevice device, string disambiguatedModel, DetectResult? detect)
    {
        // Engine-reported category first (grouping must never be
        // guessed from the display name); inference only when the
        // engine reported none.
        var category = (device.Category ?? "").Trim().ToLowerInvariant() switch
        {
            "motherboard" => DeviceCategory.Motherboard,
            "ram" => DeviceCategory.Ram,
            "keyboard" or "mouse" or "headset" or "mousepad" =>
                DeviceCategory.Peripheral,
            "gpu" => DeviceCategory.Controller,
            "fans" or "strips" or "argb" => DeviceCategory.FansAndStrips,
            _ => DeviceIdentifierMatcher.InferCategory(null, device.Name)
        };
        var mfr = DeviceIdentifierMatcher.InferManufacturer(device.Name, null);
        var isPending = device.Name.Contains("MS68", StringComparison.OrdinalIgnoreCase) ||
                        device.Name.Contains("Model O", StringComparison.OrdinalIgnoreCase) ||
                        device.Name.Contains("Razer", StringComparison.OrdinalIgnoreCase);
        var isGpu = mfr is "NVIDIA" or "AMD" ||
                    device.Name.Contains("GPU", StringComparison.OrdinalIgnoreCase) ||
                    string.Equals(device.Category, "gpu",
                        StringComparison.OrdinalIgnoreCase);
        // Engine status word first; the free-text detail is only a
        // fallback. Parsing Detail alone dropped PENDING CAPTURE /
        // BLOCKED labels the engine had actually reported.
        var status = isGpu || category == DeviceCategory.Ram
            ? CapabilityStatus.Blocked
            : isPending ? CapabilityStatus.PendingCapture
            : DeviceIdentifierMatcher.ParseStatus(
                string.IsNullOrWhiteSpace(device.Status)
                    ? device.Detail : device.Status);
        if (status == CapabilityStatus.Verified) status = CapabilityStatus.DetectedOnly;

        return new DeviceCapabilityRecord(
            DeviceId: $"generic:device:{disambiguatedModel}",
            Manufacturer: mfr,
            Model: disambiguatedModel,
            HardwareRevision: "Detected",
            Category: category,
            InterfaceType: isGpu ? "PCIe/Display" : "USB HID",
            DetectionMethod: "Engine Device Enumeration",
            Vid: null,
            Pid: null,
            SupportedZones: Array.Empty<string>(),
            SupportedEffects: Array.Empty<string>(),
            ColourFormat: "#RRGGBB",
            SupportsBrightness: false,
            SupportsSpeed: false,
            SupportsDirection: false,
            SafeReadSupported: false,
            SafeWriteSupported: false,
            ProtocolVersion: isPending ? "Pending capture" : "Not verified",
            Status: status,
            ConfidenceScore: 0.75,
            VerificationEvidence: device.Detail,
            Limitations: isGpu
                ? "GPU RGB writes are disabled for safety."
                : isPending
                    ? "Pending hardware protocol capture — zero-write."
                    : "Detected only — zero-write enforced.",
            AdapterId: AdapterId,
            Present: device.Present,
            Active: false);
    }

    public IReadOnlyList<string> EnumerateZones(DeviceCapabilityRecord record) => Array.Empty<string>();
    public IReadOnlyList<string> EnumerateEffects(DeviceCapabilityRecord record, DetectResult? detect) => Array.Empty<string>();
    public string ConvertColour(string hex, AppState state) => ColourEngine.ApplyHex(hex, state);
    public string? TryReadState(DeviceCapabilityRecord record, AppState state) => null;

    public Task<ApplyOutcome> ApplyStateAsync(
        DeviceCapabilityRecord record, IReadOnlyList<string> zones, CancellationToken ct = default) =>
        Task.FromResult(new ApplyOutcome(false, false,
            $"{record.Model}: {record.ControlExplanation}"));

    public string GetDiagnostics(DeviceCapabilityRecord record) =>
        $"{record.Manufacturer} {record.Model} | {record.StatusBadge} | Zero-write enforced | Adapter: {AdapterId}";
}

/// <summary>
/// Unified cross-brand synchronization engine (Phase 3C).
/// Coordinates sync groups across adapters, checks per-device effect/capability
/// compatibility, never forces identical commands onto incompatible devices,
/// and reconciles state cleanly on partial/failed applies.
/// </summary>
public sealed record SyncGroupPlan(
    string GroupName,
    IReadOnlyList<DeviceCapabilityRecord> ParticipatingDevices,
    IReadOnlyList<(DeviceCapabilityRecord Device, string Reason)> ExcludedDevices);

public static class CrossBrandSyncEngine
{
    public static SyncGroupPlan PlanSync(
        string groupName,
        IReadOnlyList<DeviceCapabilityRecord> devices,
        string requestedEffectBackendName,
        DetectResult? detect)
    {
        var participating = new List<DeviceCapabilityRecord>();
        var excluded = new List<(DeviceCapabilityRecord, string)>();

        foreach (var dev in devices)
        {
            if (!dev.Present)
            {
                excluded.Add((dev, "Device is not connected."));
                continue;
            }
            if (!dev.CanControl)
            {
                excluded.Add((dev, dev.ControlExplanation));
                continue;
            }
            var supportsEffect = dev.SupportedEffects.Any(e =>
                string.Equals(EffectRegistry.Normalize(e),
                    EffectRegistry.Normalize(requestedEffectBackendName),
                    StringComparison.OrdinalIgnoreCase));
            if (!supportsEffect)
            {
                excluded.Add((dev, $"Effect \"{requestedEffectBackendName}\" is not supported by this device."));
                continue;
            }
            participating.Add(dev);
        }
        return new SyncGroupPlan(groupName, participating, excluded);
    }
}
