using System.Security.Cryptography;
using System.Text.RegularExpressions;

namespace NrgbWinUI.Services;

/// <summary>
/// Update / install / rollback contract. This layer verifies and
/// decides; it never downloads, never elevates and never executes
/// anything. An update package is only ever *eligible* when its
/// name is the exact unversioned package name and its SHA-256
/// matches the expected digest supplied with the release. An
/// installed update is not claimed working until the new build
/// passes startup validation; a failed validation rolls back to
/// the preserved previous copy with settings untouched.
/// Installer/updater execution itself is Windows-only work and is
/// reported honestly as not run until it is run on Windows.
/// </summary>
public static class UpdateContract
{
    public const string PackageFileName = "NRGB-NATIVE-COMPLETE.zip";

    /// <summary>Generous ceiling for a release package (2 GiB).</summary>
    public const long MaxPackageBytes = 2L * 1024 * 1024 * 1024;

    private static readonly Regex VersionedName = new(
        @"(?i)NRGB-[A-Z-]*V\d|NRGB[^\\\/]*\d+\.\d+",
        RegexOptions.Compiled);

    public enum PackageDecision
    {
        Eligible,
        WrongName,
        Missing,
        IntegrityMismatch,
        NoExpectedDigest
    }

    public static bool IsExpectedPackageName(string? fileName) =>
        string.Equals(fileName, PackageFileName, StringComparison.Ordinal) &&
        !VersionedName.IsMatch(fileName ?? "");

    /// <summary>SHA-256 of a file, lowercase hex. Read-only.</summary>
    public static async Task<string?> Sha256HexAsync(string path)
    {
        try
        {
            await using var stream = File.OpenRead(path);
            var hash = await SHA256.HashDataAsync(stream);
            return Convert.ToHexString(hash).ToLowerInvariant();
        }
        catch
        {
            return null;
        }
    }

    /// <summary>
    /// Verify a candidate package. Anything other than Eligible is
    /// a hard refusal: the package is never opened, extracted or
    /// executed, and the running install is left exactly as it was.
    /// </summary>
    public static async Task<PackageDecision> VerifyPackageAsync(
        string path, string? expectedSha256Hex)
    {
        if (!IsExpectedPackageName(Path.GetFileName(path)))
            return PackageDecision.WrongName;
        if (string.IsNullOrWhiteSpace(expectedSha256Hex) ||
            expectedSha256Hex.Trim().Length != 64 ||
            !expectedSha256Hex.Trim().All(Uri.IsHexDigit))
            return PackageDecision.NoExpectedDigest;
        if (!File.Exists(path)) return PackageDecision.Missing;
        // A package far beyond any plausible release size is
        // refused before hashing, never streamed unbounded.
        if (new FileInfo(path).Length > MaxPackageBytes)
            return PackageDecision.IntegrityMismatch;
        var actual = await Sha256HexAsync(path);
        return actual is not null && string.Equals(
                actual, expectedSha256Hex.Trim(),
                StringComparison.OrdinalIgnoreCase)
            ? PackageDecision.Eligible
            : PackageDecision.IntegrityMismatch;
    }

    /// <summary>Unverified code is never executed. No exceptions.</summary>
    public static bool MayExecute(PackageDecision decision) =>
        decision == PackageDecision.Eligible;

    /// <summary>
    /// Startup-validation marker for a freshly installed build.
    /// Written before first launch of the new build; cleared only
    /// when that build proves itself (settings load + engine
    /// detect answered, or an honest unavailable state). If the
    /// marker survives a launch, that launch failed validation
    /// and rollback is required instead of claiming success.
    /// </summary>
    public sealed class StartupValidation
    {
        public bool PendingValidation { get; set; }
        public string BuildIdentifier { get; set; } = "";
        public int FailedLaunches { get; set; }
    }

    public enum StartupOutcome
    {
        Validated,
        RollbackRequired,
        NoPendingInstall
    }

    public static StartupOutcome DecideStartup(
        StartupValidation? marker, bool selfCheckPassed)
    {
        if (marker is null || !marker.PendingValidation)
            return StartupOutcome.NoPendingInstall;
        return selfCheckPassed
            ? StartupOutcome.Validated
            : StartupOutcome.RollbackRequired;
    }

    /// <summary>
    /// Rollback preserves user data by construction: only program
    /// files are restored; the per-user settings/profile folder is
    /// never part of the package and is never touched.
    /// </summary>
    public static readonly string[] PreservedOnUpdateOrRollback =
    {
        "settings.json", "last-look.json", "profiles", "logs"
    };

    public static string StatusText(PackageDecision decision) => decision switch
    {
        PackageDecision.Eligible =>
            "Update package verified; it is not installed or working until startup validation passes",
        PackageDecision.WrongName =>
            "Update refused: unexpected package name; nothing was opened",
        PackageDecision.Missing =>
            "Update refused: package file is missing; nothing changed",
        PackageDecision.IntegrityMismatch =>
            "Update refused: integrity check failed; the package was not opened or run",
        _ =>
            "Update refused: no expected integrity digest; nothing was opened"
    };
}
