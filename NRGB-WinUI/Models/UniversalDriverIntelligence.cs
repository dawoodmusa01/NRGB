using NrgbWinUI.Services;

namespace NrgbWinUI.Models;

/// <summary>Granular V1.6 Universal Driver Intelligence &amp; Compatibility statuses.</summary>
public enum UniversalDriverStatus
{
    UpToDate,
    UpdateAvailable,
    OptionalUpdate,
    InstalledGenericDriver,
    VendorDriverAvailable,
    DriverMissing,
    NotFound,
    ManualRequired,
    NotVerified,
    Unsupported,
    Blocked
}

public enum DriverMatchBasis
{
    ExactModelAndRevision,
    ExactHardwareId,
    ValidCompatibleId,
    VerifiedVendorPackage,
    CompatibleGenericWindows,
    NoMatch
}

public enum DriverSourceType
{
    MicrosoftWindowsUpdate,
    OfficialOem,
    OfflineImport
}

public enum DriverDownloadState
{
    Queued,
    Downloading,
    Paused,
    CompletedVerified,
    CompletedUnverified,
    Cancelled,
    Failed
}

public sealed record UniversalHardwareItem(
    string DeviceId,
    string DeviceName,
    string Manufacturer,
    string DeviceClass,
    DriverCategory Category,
    string HardwareId,
    IReadOnlyList<string> CompatibleIds,
    string DeviceInstanceId,
    string HardwareRevision,
    string ProviderName,
    bool IsMicrosoftGeneric,
    string InstalledVersion,
    string? DriverDate,
    string InfName,
    string DeviceStatus,
    bool WindowsCompatible,
    bool IsUnknownDevice,
    string? StorageBusType = null,
    string? GpuAdapterType = null);

public sealed record UniversalHardwareProfile(
    string WindowsVersion,
    string WindowsBuild,
    string Architecture,
    string MotherboardManufacturer,
    string MotherboardModel,
    string MotherboardRevision,
    string Chipset,
    bool ExactMotherboardMatch,
    DateTimeOffset CapturedUtc,
    IReadOnlyList<UniversalHardwareItem> Items,
    IReadOnlyList<string> Errors,
    IReadOnlyList<string> Warnings);

public sealed record DriverCatalogEntry(
    string EntryId,
    string Manufacturer,
    string ProductFamily,
    string ExactModel,
    string HardwareRevision,
    IReadOnlyList<string> HardwareIdentifiers,
    DriverCategory Category,
    string? PackageVersion,
    string? ReleaseDate,
    string WindowsCompatibility,
    string Architecture,
    string OfficialSourceUrl,
    string PublisherIdentity,
    DriverSignatureStatus SignatureStatus,
    string? PackageHashSha256,
    string SourceVerificationStatus,
    DateTimeOffset LastCheckedUtc);

public sealed record DriverCatalogSnapshot(
    int SchemaVersion,
    long CatalogSequence,
    DateTimeOffset PublishedUtc,
    DateTimeOffset ExpiresUtc,
    string? CatalogSignature,
    IReadOnlyList<DriverCatalogEntry> Entries);

public sealed record DriverMatchEvidence(
    bool Matched,
    double ConfidenceScore,
    DriverMatchBasis MatchBasis,
    UniversalDriverStatus Status,
    string Reason);

public sealed record DriverPackageCandidate(
    string CandidateId,
    string TargetDeviceId,
    string Title,
    DriverSourceType SourceType,
    string SourceProviderName,
    string Manufacturer,
    string? PackageVersion,
    string? ReleaseDate,
    long? DownloadSizeBytes,
    string SupportedWindows,
    string Architecture,
    IReadOnlyList<string> CompatibleHardwareIds,
    string OfficialDownloadUrl,
    bool IsOptionalUpdate,
    bool RequiresManualDownload,
    string ManualGuidance,
    string IntegrityStatus,
    string? ExpectedSha256,
    DriverMatchEvidence MatchEvidence);

public sealed record DriverDownloadRecord(
    string DownloadId,
    DriverPackageCandidate Candidate,
    string DestinationPath,
    long BytesReceived,
    long TotalBytes,
    bool Resumable,
    DriverDownloadState State,
    string StatusMessage);

public sealed record DriverBackupItem(
    string DeviceId,
    string DeviceName,
    string Manufacturer,
    string Provider,
    string Version,
    string InfName,
    bool Exportable,
    string? NonExportableReason,
    string? ExportedFolder,
    string? PackageSha256,
    bool Verified);

public sealed record DriverBackupManifest(
    string BackupId,
    DateTimeOffset CreatedUtc,
    string WindowsVersion,
    string MotherboardModel,
    IReadOnlyList<DriverBackupItem> Items,
    bool Complete,
    IReadOnlyList<string> Warnings);

public sealed record DriverRestorePlan(
    string TargetDeviceId,
    string TargetDeviceName,
    string CurrentInstalledVersion,
    string CandidateVersion,
    bool SignatureValid,
    bool IntegrityValid,
    bool CompatibleWithHardware,
    bool RollbackAvailable,
    bool RequiresReboot,
    bool Allowed,
    string BlockedOrGuidanceReason,
    string RecoveryInstructions);

public sealed record DriverSourceHealthRecord(
    string ProviderName,
    string OfficialUrl,
    bool HttpsValid,
    bool Reachable,
    DateTimeOffset LastCheckedUtc,
    string StatusMessage);

public sealed record OfflineHardwareReport(
    DateTimeOffset GeneratedUtc,
    string WindowsVersion,
    string Architecture,
    string MotherboardModel,
    IReadOnlyList<UniversalHardwareItem> MissingDriverDevices,
    IReadOnlyList<UniversalHardwareItem> UnknownHardwareIdDevices,
    IReadOnlyList<UniversalHardwareItem> AllDevices)
{
    public string ToRedactedSummary()
    {
        var text =
            $"NRGB V1.6 Offline Hardware Report ({GeneratedUtc:u})\n" +
            $"Windows: {WindowsVersion} ({Architecture}) | Motherboard: {MotherboardModel}\n" +
            $"Total Devices: {AllDevices.Count} | Missing Drivers: {MissingDriverDevices.Count} | Unknown HWIDs: {UnknownHardwareIdDevices.Count}";
        return DiagnosticsLog.Redact(text);
    }
}

public sealed record OfflinePackageImportResult(
    bool Accepted,
    string Reason,
    string? PackagePath,
    string? Sha256,
    DriverMatchEvidence? MatchEvidence);
