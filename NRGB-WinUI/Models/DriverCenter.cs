using System.Text;
using System.Text.RegularExpressions;
using NrgbWinUI.Services;

namespace NrgbWinUI.Models;

/// <summary>Driver inventory categories in NRGB V1.5 Driver Center.</summary>
public enum DriverCategory
{
    MotherboardChipset,
    NetworkWifi,
    Bluetooth,
    Audio,
    Gpu,
    UsbController,
    RamRgbDependency,
    Peripheral,
    Other
}

/// <summary>Digital signature verification state for an installed or candidate driver.</summary>
/// <summary>Authenticode certificate chain, revocation, and catalog trust status (V1.5.1).</summary>
public enum AuthenticodeTrustStatus
{
    TrustedChain,
    CatalogSigned,
    UntrustedOrRevoked,
    UnsignedOrMissing,
    NotChecked
}

public sealed record DriverIntegrityAudit(
    AuthenticodeTrustStatus TrustStatus,
    bool CertificateChainValid,
    bool NotRevoked,
    bool CatalogSigned,
    bool PackageHashVerified,
    string? ExpectedSha256 = null,
    string? ActualSha256 = null);

public enum DriverSignatureStatus
{
    ValidSigned,
    Unsigned,
    TamperedOrInvalid,
    Unknown
}

/// <summary>Honest compatibility &amp; trust status for V1.5 Driver Center.</summary>
public enum DriverCompatibilityStatus
{
    Verified,
    Compatible,
    DetectedOnly,
    UpdateAvailable,
    NotVerified,
    Unsupported,
    Blocked,
    SourceNotVerified
}

public sealed record DriverProvider(
    string Name,
    bool IsMicrosoftGeneric,
    string PublisherIdentity);

public sealed record DriverVersionInfo(
    string VersionString,
    string? DriverDate)
{
    public static int? Compare(string? installed, string? candidate)
    {
        if (!TryParseParts(installed, out var a) || !TryParseParts(candidate, out var b))
            return null;
        var len = Math.Max(a.Length, b.Length);
        for (var i = 0; i < len; i++)
        {
            var va = i < a.Length ? a[i] : 0;
            var vb = i < b.Length ? b[i] : 0;
            if (va != vb) return va.CompareTo(vb);
        }
        return 0;
    }

    public static bool TryParseParts(string? version, out int[] parts)
    {
        parts = Array.Empty<int>();
        if (string.IsNullOrWhiteSpace(version)) return false;
        var clean = version.Trim();
        if (!Regex.IsMatch(clean, @"^\d+(\.\d+){0,3}$")) return false;
        var segs = clean.Split('.');
        var parsed = new int[segs.Length];
        for (var i = 0; i < segs.Length; i++)
        {
            if (!int.TryParse(segs[i], out parsed[i]) || parsed[i] < 0)
                return false;
        }
        parts = parsed;
        return true;
    }
}

public sealed record DriverPackageMetadata(
    string InfName,
    string? InfSection,
    string HardwareId,
    IReadOnlyList<string> CompatibleIds,
    string DeviceInstanceId,
    string? DriverStorePath);

public sealed record DriverRecord(
    string DeviceId,
    string DeviceName,
    string Manufacturer,
    DriverCategory Category,
    string HardwareId,
    string DeviceInstanceId,
    DriverProvider Provider,
    DriverVersionInfo InstalledVersion,
    DriverPackageMetadata PackageMetadata,
    DriverSignatureStatus SignatureStatus,
    DriverCompatibilityStatus CompatibilityStatus,
    bool UpdateAvailable,
    string? LatestOfficialVersion,
    string? OfficialSourceUrl,
    string SourceVerificationStatus,
    string RgbControlNote,
    IReadOnlyList<string> Dependencies,
    IReadOnlyList<string> Warnings,
    DriverIntegrityAudit? IntegrityAudit = null)
{
    public string StatusBadge => CompatibilityStatus switch
    {
        DriverCompatibilityStatus.Verified => "VERIFIED",
        DriverCompatibilityStatus.Compatible => "COMPATIBLE",
        DriverCompatibilityStatus.DetectedOnly => "DETECTED ONLY",
        DriverCompatibilityStatus.UpdateAvailable => "UPDATE AVAILABLE",
        DriverCompatibilityStatus.NotVerified => "NOT VERIFIED",
        DriverCompatibilityStatus.Unsupported => "UNSUPPORTED",
        DriverCompatibilityStatus.Blocked => "BLOCKED",
        DriverCompatibilityStatus.SourceNotVerified => "SOURCE NOT VERIFIED",
        _ => "NOT VERIFIED"
    };

    public string SignatureLabel => SignatureStatus switch
    {
        DriverSignatureStatus.ValidSigned => "Signed (Valid)",
        DriverSignatureStatus.Unsigned => "Unsigned (Blocked)",
        DriverSignatureStatus.TamperedOrInvalid => "Invalid / Tampered (Blocked)",
        _ => "Signature Unknown"
    };
}

public sealed record MotherboardChipsetEntry(
    string Manufacturer,
    string ExactModel,
    string HardwareRevision,
    string Platform,
    string Chipset,
    IReadOnlyList<string> OnboardControllers,
    bool ModelSpecificVerified,
    string OfficialSourceUrl,
    string RetrievedDate,
    string Notes);

/// <summary>
/// Structured motherboard &amp; chipset compatibility database (V1.5 Section 4).
/// Distinguishes exact model-specific verification from generic chipset/catalogue entries.
/// Never claims whole-brand or whole-platform compatibility from a single model.
/// </summary>
public static class MotherboardCompatibilityDatabase
{
    public static readonly IReadOnlyList<MotherboardChipsetEntry> Entries = new[]
    {
        new MotherboardChipsetEntry(
            Manufacturer: "ASUS",
            ExactModel: "TUF GAMING B850M-E WIFI",
            HardwareRevision: "Rev 1.xx",
            Platform: "AMD AM5",
            Chipset: "AMD B850",
            OnboardControllers: new[]
            {
                "ASUS Aura USB HID RGB Controller (0B05:19AF)",
                "Realtek 2.5Gb Ethernet Controller",
                "Wi-Fi 6E / Bluetooth 5.3 Wireless Controller",
                "Realtek High Definition Audio Codec",
                "AMD AM5 USB4 / USB 3.2 Gen 2 Controllers"
            },
            ModelSpecificVerified: true,
            OfficialSourceUrl: "https://www.asus.com/motherboards-components/motherboards/tuf-gaming/tuf-gaming-b850m-e-wifi/helpdesk_download/",
            RetrievedDate: "2026-12-15",
            Notes: "Priority reference system. Model-specific verification applies only to this exact model and USB HID 0B05:19AF."),
        new MotherboardChipsetEntry(
            Manufacturer: "ASUS",
            ExactModel: "PRIME X570-P",
            HardwareRevision: "Any",
            Platform: "AMD AM4",
            Chipset: "AMD X570",
            OnboardControllers: new[]
            {
                "Realtek RTL8111H Gigabit LAN",
                "Realtek S1200A Audio Codec",
                "AMD X570 USB 3.2 Gen 2 Controllers"
            },
            ModelSpecificVerified: false,
            OfficialSourceUrl: "https://www.asus.com/motherboards-components/motherboards/prime/prime-x570-p/helpdesk_download/",
            RetrievedDate: "2026-12-15",
            Notes: "Catalogue entry only; RGB controller and driver set not physically verified on this system."),
        new MotherboardChipsetEntry(
            Manufacturer: "ASUS",
            ExactModel: "ROG STRIX X870E-E GAMING WIFI",
            HardwareRevision: "Any",
            Platform: "AMD AM5",
            Chipset: "AMD X870E",
            OnboardControllers: new[]
            {
                "Realtek 5Gb Ethernet Controller",
                "Wi-Fi 7 / Bluetooth 5.4 Wireless Controller",
                "Realtek ALC4080 Audio Codec",
                "AMD X870E USB4 Controllers"
            },
            ModelSpecificVerified: false,
            OfficialSourceUrl: "https://rog.asus.com/motherboards/rog-strix/rog-strix-x870e-e-gaming-wifi/helpdesk_download/",
            RetrievedDate: "2026-12-15",
            Notes: "Generic AM5 chipset reference only; not physically verified."),
        new MotherboardChipsetEntry(
            Manufacturer: "MSI",
            ExactModel: "MAG B650 TOMAHAWK WIFI",
            HardwareRevision: "Any",
            Platform: "AMD AM5",
            Chipset: "AMD B650",
            OnboardControllers: new[]
            {
                "Realtek RTL8125BG 2.5G LAN",
                "AMD RZ616 Wi-Fi 6E / Bluetooth 5.2",
                "Realtek ALC4080 Audio Codec"
            },
            ModelSpecificVerified: false,
            OfficialSourceUrl: "https://www.msi.com/Motherboard/MAG-B650-TOMAHAWK-WIFI/support",
            RetrievedDate: "2026-12-15",
            Notes: "Catalogue/chipset reference only; not physically verified."),
        new MotherboardChipsetEntry(
            Manufacturer: "MSI",
            ExactModel: "MPG Z790 CARBON WIFI",
            HardwareRevision: "Any",
            Platform: "Intel LGA1700",
            Chipset: "Intel Z790",
            OnboardControllers: new[]
            {
                "Intel 2.5Gbps LAN",
                "Intel Wi-Fi 6E / Bluetooth 5.3",
                "Realtek ALC4080 Audio Codec"
            },
            ModelSpecificVerified: false,
            OfficialSourceUrl: "https://www.msi.com/Motherboard/MPG-Z790-CARBON-WIFI/support",
            RetrievedDate: "2026-12-15",
            Notes: "Intel desktop reference only; not physically verified."),
        new MotherboardChipsetEntry(
            Manufacturer: "GIGABYTE",
            ExactModel: "B650 AORUS ELITE AX",
            HardwareRevision: "Rev 1.0/1.1/1.2",
            Platform: "AMD AM5",
            Chipset: "AMD B650",
            OnboardControllers: new[]
            {
                "Realtek 2.5GbE LAN",
                "Wi-Fi 6E / Bluetooth 5.2 (revision-dependent)",
                "Realtek Audio Codec"
            },
            ModelSpecificVerified: false,
            OfficialSourceUrl: "https://www.gigabyte.com/Motherboard/B650-AORUS-ELITE-AX-rev-10-11/support",
            RetrievedDate: "2026-12-15",
            Notes: "Revision-sensitive Wi-Fi/BT hardware; match exact PCB revision before driver selection."),
        new MotherboardChipsetEntry(
            Manufacturer: "GIGABYTE",
            ExactModel: "Z790 AORUS MASTER",
            HardwareRevision: "Rev 1.0",
            Platform: "Intel LGA1700",
            Chipset: "Intel Z790",
            OnboardControllers: new[]
            {
                "Marvell AQtion 10GbE LAN",
                "Intel Wi-Fi 6E / Bluetooth 5.3",
                "ESS Sabre / Realtek ALC1220 Audio"
            },
            ModelSpecificVerified: false,
            OfficialSourceUrl: "https://www.gigabyte.com/Motherboard/Z790-AORUS-MASTER-rev-10/support",
            RetrievedDate: "2026-12-15",
            Notes: "Intel desktop reference only; not physically verified."),
        new MotherboardChipsetEntry(
            Manufacturer: "ASRock",
            ExactModel: "B650M Pro RS",
            HardwareRevision: "Any",
            Platform: "AMD AM5",
            Chipset: "AMD B650",
            OnboardControllers: new[]
            {
                "Realtek Dragon 2.5G LAN",
                "Realtek ALC897 Audio Codec",
                "AMD B650 USB 3.2 Controllers"
            },
            ModelSpecificVerified: false,
            OfficialSourceUrl: "https://www.asrock.com/mb/AMD/B650M%20Pro%20RS/index.asp#Download",
            RetrievedDate: "2026-12-15",
            Notes: "Catalogue reference only; not physically verified."),
        new MotherboardChipsetEntry(
            Manufacturer: "ASRock",
            ExactModel: "Z790 Steel Legend WiFi",
            HardwareRevision: "Any",
            Platform: "Intel LGA1700",
            Chipset: "Intel Z790",
            OnboardControllers: new[]
            {
                "Realtek 2.5G LAN",
                "802.11ax Wi-Fi 6E / Bluetooth",
                "Realtek ALC897 Audio Codec"
            },
            ModelSpecificVerified: false,
            OfficialSourceUrl: "https://www.asrock.com/mb/Intel/Z790%20Steel%20Legend%20WiFi/index.asp#Download",
            RetrievedDate: "2026-12-15",
            Notes: "Intel desktop reference only; not physically verified.")
    };

    public static (MotherboardChipsetEntry? Entry, bool ExactModelMatch, bool RevisionMatched)
        Match(string? manufacturer, string? model, string? revision = null)
    {
        if (string.IsNullOrWhiteSpace(model))
            return (null, false, false);
        var cleanModel = model.Trim();
        var cleanMfg = (manufacturer ?? "").Trim();

        var exact = Entries.FirstOrDefault(e =>
            cleanModel.Contains(e.ExactModel, StringComparison.OrdinalIgnoreCase) &&
            (string.IsNullOrEmpty(cleanMfg) ||
             cleanMfg.Contains(e.Manufacturer, StringComparison.OrdinalIgnoreCase)));
        if (exact is null)
            return (null, false, false);

        var revMatched = string.IsNullOrWhiteSpace(revision) ||
            string.Equals(exact.HardwareRevision, "Any", StringComparison.OrdinalIgnoreCase) ||
            revision.Trim().Contains(exact.HardwareRevision, StringComparison.OrdinalIgnoreCase);

        return (exact, true, revMatched);
    }
}

public sealed record DriverSourceEntry(
    string SourceId,
    string Manufacturer,
    string ProductFamily,
    IReadOnlyList<string> ExactSupportedModels,
    string OfficialSourceUrl,
    DriverCategory Category,
    string? PackageVersion,
    string? ReleaseDate,
    string SupportedWindowsVersions,
    string HardwareRevisionConstraints,
    string VerificationStatus,
    string LastCheckedDate);

/// <summary>
/// Official manufacturer driver source registry (V1.5 Section 6).
/// Uses official manufacturer domains only; never scrapes unofficial driver sites
/// or fabricates package versions when unverified.
/// </summary>
public static class DriverSourceRegistry
{
    private static readonly string[] _allowedDomains =
    {
        "asus.com", "rog.asus.com", "msi.com", "gigabyte.com", "asrock.com",
        "corsair.com", "gskill.com", "kingston.com", "teamgroupinc.com",
        "intel.com", "amd.com", "nvidia.com"
    };

    public static readonly IReadOnlyList<DriverSourceEntry> Entries = new[]
    {
        new DriverSourceEntry(
            "asus-b850m-e-wifi",
            "ASUS",
            "TUF GAMING AM5 Motherboards",
            new[] { "TUF GAMING B850M-E WIFI" },
            "https://www.asus.com/motherboards-components/motherboards/tuf-gaming/tuf-gaming-b850m-e-wifi/helpdesk_download/",
            DriverCategory.MotherboardChipset,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Rev 1.xx",
            VerificationStatus: "VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "amd-am5-chipset",
            "AMD",
            "AMD AM5 / AM4 Chipset Drivers",
            new[] { "AMD B850", "AMD X870E", "AMD B650", "AMD X570" },
            "https://www.amd.com/en/support/download/drivers.html",
            DriverCategory.MotherboardChipset,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Chipset family match required",
            VerificationStatus: "VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "intel-desktop-chipset",
            "Intel",
            "Intel Desktop Chipset / Wi-Fi / Bluetooth",
            new[] { "Intel Z790", "Intel Wi-Fi 6E", "Intel Ethernet" },
            "https://www.intel.com/content/www/us/en/download-center/home.html",
            DriverCategory.MotherboardChipset,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Exact PCI/USB hardware ID required",
            VerificationStatus: "VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "nvidia-geforce-display",
            "NVIDIA",
            "GeForce Display Drivers",
            new[] { "GeForce GTX / RTX Series" },
            "https://www.nvidia.com/en-us/geforce/drivers/",
            DriverCategory.Gpu,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Display driver only — GPU RGB writes blocked",
            VerificationStatus: "VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "amd-radeon-display",
            "AMD",
            "Radeon Software Display Drivers",
            new[] { "Radeon RX Series" },
            "https://www.amd.com/en/support/download/drivers.html",
            DriverCategory.Gpu,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Display driver only — GPU RGB writes blocked",
            VerificationStatus: "VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "msi-motherboard-support",
            "MSI",
            "MSI Motherboard Support",
            new[] { "MAG B650 TOMAHAWK WIFI", "MPG Z790 CARBON WIFI" },
            "https://www.msi.com/support/download",
            DriverCategory.MotherboardChipset,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Exact board model required",
            VerificationStatus: "SOURCE NOT VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "gigabyte-motherboard-support",
            "GIGABYTE",
            "GIGABYTE Motherboard Support",
            new[] { "B650 AORUS ELITE AX", "Z790 AORUS MASTER" },
            "https://www.gigabyte.com/Support/Consumer/Download",
            DriverCategory.MotherboardChipset,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Exact PCB revision required",
            VerificationStatus: "SOURCE NOT VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "asrock-motherboard-support",
            "ASRock",
            "ASRock Motherboard Support",
            new[] { "B650M Pro RS", "Z790 Steel Legend WiFi" },
            "https://www.asrock.com/support/index.asp?cat=Drivers",
            DriverCategory.MotherboardChipset,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Exact board model required",
            VerificationStatus: "SOURCE NOT VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "corsair-support",
            "Corsair",
            "Corsair RGB Controllers & Memory",
            new[] { "Corsair RGB Controllers", "Corsair Vengeance RGB" },
            "https://www.corsair.com/us/en/s/downloads",
            DriverCategory.RamRgbDependency,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "Optional vendor software; never auto-installed",
            VerificationStatus: "SOURCE NOT VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "gskill-support",
            "G.SKILL",
            "G.SKILL DDR5 / DDR4 RGB Memory",
            new[] { "Trident Z5 Neo DDR5", "Trident Z RGB" },
            "https://www.gskill.com/downloads",
            DriverCategory.RamRgbDependency,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "RAM SMBus/SPD writes blocked in NRGB",
            VerificationStatus: "SOURCE NOT VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "kingston-support",
            "Kingston",
            "Kingston FURY Memory & Peripherals",
            new[] { "Kingston FURY Beast RGB", "Kingston FURY Renegade" },
            "https://www.kingston.com/en/support",
            DriverCategory.RamRgbDependency,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "RAM SMBus/SPD writes blocked in NRGB",
            VerificationStatus: "SOURCE NOT VERIFIED",
            LastCheckedDate: "2026-12-15"),
        new DriverSourceEntry(
            "teamgroup-support",
            "TeamGroup",
            "TeamGroup T-FORCE RGB Memory",
            new[] { "T-FORCE DELTA RGB DDR5" },
            "https://www.teamgroupinc.com/en/support/download.php",
            DriverCategory.RamRgbDependency,
            PackageVersion: null,
            ReleaseDate: null,
            SupportedWindowsVersions: "Windows 11 64-bit / Windows 10 64-bit",
            HardwareRevisionConstraints: "RAM SMBus/SPD writes blocked in NRGB",
            VerificationStatus: "SOURCE NOT VERIFIED",
            LastCheckedDate: "2026-12-15")
    };

    public static bool IsOfficialSourceUrl(string? url)
    {
        if (string.IsNullOrWhiteSpace(url)) return false;
        if (!Uri.TryCreate(url.Trim(), UriKind.Absolute, out var uri)) return false;
        if (uri.Scheme != Uri.UriSchemeHttps) return false;
        var host = uri.Host.ToLowerInvariant();
        return _allowedDomains.Any(d =>
            host == d || host.EndsWith("." + d, StringComparison.Ordinal));
    }

    public static DriverSourceEntry? FindOfficialSource(string? manufacturer, string? model = null)
    {
        if (string.IsNullOrWhiteSpace(manufacturer)) return null;
        var mfg = manufacturer.Trim();
        if (!string.IsNullOrWhiteSpace(model))
        {
            var exact = Entries.FirstOrDefault(e =>
                string.Equals(e.Manufacturer, mfg, StringComparison.OrdinalIgnoreCase) &&
                e.ExactSupportedModels.Any(m =>
                    model.Contains(m, StringComparison.OrdinalIgnoreCase)));
            if (exact is not null) return exact;
        }
        return Entries.FirstOrDefault(e =>
            string.Equals(e.Manufacturer, mfg, StringComparison.OrdinalIgnoreCase));
    }
}

public sealed record DriverUpdateAuditRecord(
    DateTimeOffset TimestampUtc,
    string DeviceId,
    string DeviceName,
    string PreviousVersion,
    string TargetVersion,
    bool Succeeded,
    string ResultMessage);

public sealed record DriverDiagnosticsReport(
    string WindowsVersion,
    string WindowsBuild,
    string MotherboardModel,
    string MotherboardRevision,
    string Chipset,
    DateTimeOffset ScanTimestampUtc,
    IReadOnlyList<DriverRecord> Drivers,
    MotherboardChipsetEntry? MotherboardMatch,
    bool ExactModelMatch,
    IReadOnlyList<string> Errors,
    IReadOnlyList<string> Warnings)
{
    public string ToRedactedText()
    {
        var sb = new StringBuilder();
        sb.AppendLine("NRGB V1.5 Driver Center Diagnostics Report");
        sb.AppendLine($"Scan Timestamp (UTC): {ScanTimestampUtc:yyyy-MM-dd HH:mm:ss}Z");
        sb.AppendLine($"Windows: {WindowsVersion} (Build {WindowsBuild})");
        sb.AppendLine($"Motherboard: {MotherboardModel} (Rev: {MotherboardRevision})");
        sb.AppendLine($"Chipset: {Chipset} | Exact DB Match: {ExactModelMatch}");
        sb.AppendLine($"Drivers Recorded: {Drivers.Count}");
        sb.AppendLine();

        foreach (var d in Drivers)
        {
            var redactedInstance = DiagnosticsLog.Redact(d.DeviceInstanceId);
            var redactedHwId = DiagnosticsLog.Redact(d.HardwareId);
            sb.AppendLine($"- [{d.StatusBadge}] {d.DeviceName} ({d.Manufacturer})");
            sb.AppendLine($"  Category: {d.Category} | Provider: {d.Provider.Name} | Generic: {d.Provider.IsMicrosoftGeneric}");
            sb.AppendLine($"  Version: {d.InstalledVersion.VersionString} | Date: {d.InstalledVersion.DriverDate ?? "unknown"} | INF: {d.PackageMetadata.InfName}");
            sb.AppendLine($"  Signature: {d.SignatureLabel} | Source: {d.SourceVerificationStatus}");
            sb.AppendLine($"  Hardware ID: {redactedHwId}");
            sb.AppendLine($"  Instance ID: {redactedInstance}");
            sb.AppendLine($"  RGB Note: {d.RgbControlNote}");
        }

        if (Warnings.Count > 0)
        {
            sb.AppendLine();
            sb.AppendLine("Warnings:");
            foreach (var w in Warnings) sb.AppendLine($"  * {DiagnosticsLog.Redact(w)}");
        }
        if (Errors.Count > 0)
        {
            sb.AppendLine();
            sb.AppendLine("Errors:");
            foreach (var e in Errors) sb.AppendLine($"  * {DiagnosticsLog.Redact(e)}");
        }
        return DiagnosticsLog.Redact(sb.ToString());
    }
}
