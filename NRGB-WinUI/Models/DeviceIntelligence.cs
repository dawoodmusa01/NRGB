using NrgbWinUI.Services;

namespace NrgbWinUI.Models;

/// <summary>
/// Centralized capability statuses for Phase 1 Device Intelligence.
/// Detection never implies control capability.
/// </summary>
public enum CapabilityStatus
{
    Verified,
    Compatible,
    DetectedOnly,
    Unsupported,
    Experimental,
    PendingCapture,
    NotVerified,
    Blocked
}

/// <summary>Device category for unified filtering across all brands.</summary>
public enum DeviceCategory
{
    Motherboard,
    Ram,
    FansAndStrips,
    Controller,
    Peripheral
}

/// <summary>
/// Centralized capability record for one discovered hardware device/controller.
/// Combines hardware identity, interface, supported zones/effects, colour format,
/// safety permissions, verification evidence, and known limitations.
/// </summary>
public sealed record DeviceCapabilityRecord(
    string DeviceId,
    string Manufacturer,
    string Model,
    string HardwareRevision,
    DeviceCategory Category,
    string InterfaceType,
    string DetectionMethod,
    string? Vid,
    string? Pid,
    IReadOnlyList<string> SupportedZones,
    IReadOnlyList<string> SupportedEffects,
    string ColourFormat,
    bool SupportsBrightness,
    bool SupportsSpeed,
    bool SupportsDirection,
    bool SafeReadSupported,
    bool SafeWriteSupported,
    string ProtocolVersion,
    CapabilityStatus Status,
    double ConfidenceScore,
    string VerificationEvidence,
    string Limitations,
    string AdapterId,
    bool Present,
    bool Active,
    string? ControllerKey = null)
{
    public string StatusBadge => Status switch
    {
        CapabilityStatus.Verified => "VERIFIED",
        CapabilityStatus.Compatible => "COMPATIBLE",
        CapabilityStatus.DetectedOnly => "DETECTED ONLY",
        CapabilityStatus.Unsupported => "UNSUPPORTED",
        CapabilityStatus.Experimental => "EXPERIMENTAL",
        CapabilityStatus.PendingCapture => "PENDING CAPTURE",
        CapabilityStatus.Blocked => "BLOCKED",
        _ => "NOT VERIFIED"
    };

    public bool CanControl =>
        Present && Active && SafeWriteSupported &&
        Status is CapabilityStatus.Verified or CapabilityStatus.Experimental;

    public string ControlExplanation => Status switch
    {
        CapabilityStatus.Verified when CanControl =>
            "Verified controller with confirmed safe write path.",
        CapabilityStatus.Experimental when CanControl =>
            "Experimental support — requires explicit owner confirmation and opt-in.",
        CapabilityStatus.PendingCapture =>
            "Pending hardware protocol capture — zero-write enforced.",
        CapabilityStatus.Blocked =>
            "Blocked for hardware safety (e.g. RAM/SPD, GPU, 12V, or fan/pump) — zero-write.",
        CapabilityStatus.Unsupported =>
            "Unsupported device or protocol — zero-write enforced.",
        CapabilityStatus.Compatible =>
            "Catalogue-compatible only; not verified on this PC — zero-write.",
        CapabilityStatus.DetectedOnly =>
            "Detected only; no verified write protocol — zero-write enforced.",
        _ => "Not verified on this system — zero-write enforced."
    };
}

/// <summary>
/// Intelligent device identification & false-positive prevention.
/// Validates USB VID/PID, disambiguates duplicate device names, and
/// prevents guessing protocols when hardware signatures are missing.
/// </summary>
public static class DeviceIdentifierMatcher
{
    public static CapabilityStatus ParseStatus(string? raw)
    {
        var s = (raw ?? "").Trim().ToUpperInvariant();
        return s switch
        {
            "VERIFIED" => CapabilityStatus.Verified,
            "COMPATIBLE" => CapabilityStatus.Compatible,
            "DETECTED ONLY" => CapabilityStatus.DetectedOnly,
            "UNSUPPORTED" => CapabilityStatus.Unsupported,
            "EXPERIMENTAL" => CapabilityStatus.Experimental,
            "PENDING CAPTURE" => CapabilityStatus.PendingCapture,
            "BLOCKED" => CapabilityStatus.Blocked,
            _ => CapabilityStatus.NotVerified
        };
    }

    public static DeviceCategory InferCategory(string? id, string? name)
    {
        var idLow = (id ?? "").ToLowerInvariant();
        var nameLow = (name ?? "").ToLowerInvariant();
        if (idLow == "ram" || nameLow.StartsWith("ram") ||
            nameLow.Contains("trident") || nameLow.Contains("dominator") ||
            nameLow.Contains("vengeance") || nameLow.Contains("ddr"))
            return DeviceCategory.Ram;
        if (idLow == "gpu" || nameLow.Contains("gpu") ||
            nameLow.Contains("geforce") || nameLow.Contains("radeon") ||
            nameLow.Contains("rtx") || nameLow.Contains("gtx"))
            return DeviceCategory.Controller;
        if (nameLow.Contains("argb") || nameLow.Contains("strip") ||
            nameLow.Contains("fan") || nameLow.Contains("cooler"))
            return DeviceCategory.FansAndStrips;
        if (nameLow.Contains("ms68") || nameLow.Contains("model o") ||
            nameLow.Contains("razer") || nameLow.Contains("basilisk") ||
            nameLow.Contains("deathadder") || nameLow.Contains("viper") ||
            nameLow.Contains("huntsman") || nameLow.Contains("blackwidow") ||
            nameLow.Contains("keyboard") || nameLow.Contains("mouse") ||
            nameLow.Contains("headphone") || nameLow.Contains("headset"))
            return DeviceCategory.Peripheral;
        if (idLow.Contains("motherboard") || idLow.Contains("asus") ||
            nameLow.Contains("tuf") || nameLow.Contains("rog") ||
            nameLow.Contains("prime") || nameLow.Contains("b850") ||
            nameLow.Contains("x570"))
            return DeviceCategory.Motherboard;
        return DeviceCategory.Controller;
    }

    public static string InferManufacturer(string? name, string? vid)
    {
        var normVid = SafetyGate.NormalizeUsbId(vid);
        if (normVid == "0B05") return "ASUS";
        if (normVid == "1B1C") return "Corsair";
        if (normVid == "1532") return "Razer";
        var n = (name ?? "").ToLowerInvariant();
        if (n.Contains("asus") || n.Contains("tuf") || n.Contains("rog") || n.Contains("prime"))
            return "ASUS";
        if (n.Contains("corsair") || n.Contains("vengeance") || n.Contains("dominator") || n.Contains("commander"))
            return "Corsair";
        if (n.Contains("g.skill") || n.Contains("gskill") || n.Contains("trident"))
            return "G.SKILL";
        if (n.Contains("razer") || n.Contains("basilisk") ||
            n.Contains("deathadder") || n.Contains("huntsman") ||
            n.Contains("blackwidow"))
            return "Razer";
        if (n.Contains("glorious") || n.Contains("model o"))
            return "Glorious";
        if (n.Contains("ms68") || n.Contains("monsgeek"))
            return "MonsGeek";
        if (n.Contains("asrock")) return "ASRock";
        if (n.Contains("nvidia") || n.Contains("geforce") || n.Contains("rtx") || n.Contains("gtx"))
            return "NVIDIA";
        if (n.Contains("amd") || n.Contains("radeon"))
            return "AMD";
        return "Unknown";
    }

    /// <summary>
    /// Validates hardware identifiers (VID/PID) and prevents false-positive
    /// promotion: only exact 0B05:19AF with engine-confirmed VERIFIED status
    /// may earn Verified + SafeWriteSupported.
    /// </summary>
    public static bool IsExactVerifiedAsusController(string? vid, string? pid, string? state) =>
        string.Equals((state ?? "").Trim(), "VERIFIED", StringComparison.OrdinalIgnoreCase) &&
        SafetyGate.NormalizeUsbId(vid) == SafetyGate.VerifiedVid &&
        SafetyGate.NormalizeUsbId(pid) == SafetyGate.VerifiedPid;

    /// <summary>
    /// Disambiguates duplicate device names deterministically by tracking
    /// seen keys and appending #2, #3 when multiple identical devices exist.
    /// </summary>
    public static string DisambiguateModel(string baseModel, IDictionary<string, int> seenCounts)
    {
        var clean = string.IsNullOrWhiteSpace(baseModel) ? "Unknown device" : baseModel.Trim();
        if (!seenCounts.TryGetValue(clean, out var count))
        {
            seenCounts[clean] = 1;
            return clean;
        }
        count++;
        seenCounts[clean] = count;
        return $"{clean} #{count}";
    }
}
