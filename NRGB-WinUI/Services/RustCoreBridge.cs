using System.Text.Json;
using System.Runtime.InteropServices;
using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Controlled C# <-> Rust FFI bridge (nrg_ffi.dll, ABI v1).
/// Driver matching was removed with Driver Center (Dawood, 2026-12-17); native
/// Rust library is not yet compiled/present on the host.
/// </summary>
public static partial class RustCoreBridge
{
    private const string NativeDll = "nrg_ffi";
    private const uint ExpectedAbiVersion = 1;

    [StructLayout(LayoutKind.Sequential)]
    private struct NrgMatchInputNative
    {
        public IntPtr DeviceId;
        public IntPtr DeviceName;
        public IntPtr Manufacturer;
        public int Category;
        public IntPtr HardwareId;
        public IntPtr CompatibleIdsCsv;
        public IntPtr DeviceInstanceId;
        public IntPtr DeviceInfName;
        public IntPtr ProviderName;
        public int IsMicrosoftGeneric;
        public IntPtr InstalledVersion;
        public IntPtr PackageEntryId;
        public IntPtr PackageManufacturer;
        public IntPtr PackageExactModel;
        public IntPtr PackageHardwareRevision;
        public IntPtr PackageHwidsCsv;
        public IntPtr PackageInfName;
        public IntPtr PackageVersion;
        public IntPtr PackageArchitecture;
        public IntPtr PackageOfficialUrl;
        public int PackageSignatureStatus;
        public IntPtr PackageSourceStatus;
        public IntPtr MotherboardModel;
        public IntPtr MotherboardRevision;
        public IntPtr WindowsArch;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct NrgMatchOutputNative
    {
        public int Matched;
        public double ConfidenceScore;
        public int Basis;
        public int Status;
        public IntPtr Reason;
    }

    private static class Native
    {
        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern uint nrg_abi_version();

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_install_allowed();

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_match_driver(ref NrgMatchInputNative input, out NrgMatchOutputNative output);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern void nrg_free_match_output(ref NrgMatchOutputNative output);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern uint nrg_v18_capabilities();

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern void nrg_free_cstr(IntPtr ptr);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_discover_hardware_json(IntPtr cancelToken, out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_scan_driver_inventory_json(IntPtr cancelToken, out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_discover_sources_json(out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_validate_download_request(
            IntPtr url, IntPtr filename, long expectedBytes, out IntPtr outReason);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_verify_offline_package_json(
            IntPtr packagePath, IntPtr expectedSha256, out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern uint nrg_v19_capabilities();

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_rgb_list_effects_json(out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_rgb_preview_effect_json(
            IntPtr effectId, byte r, byte g, byte b, byte brightness, byte speed,
            int direction, ulong phaseMs, ushort ledCount, out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_rgb_inspect_asus_b850m_e_wifi_json(
            IntPtr motherboardModel, int controllerVerified, out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_rgb_list_adapters_json(out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern uint nrg_v20_capabilities();

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern uint nrg_v22_capabilities();

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_hardware_capability_registry_json(out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_manufacturer_profiles_json(out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_render_diffused_tube_preview_json(
            [MarshalAs(UnmanagedType.LPUTF8Str)] string effectId,
            [MarshalAs(UnmanagedType.LPUTF8Str)] string primaryHex,
            float phase,
            float timeSecs,
            int brightnessPct,
            int powerOn,
            out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_authorize_rgb_operation_json(
            IntPtr deviceId, int capabilityStateCode, int operationCode,
            int protocolVerified, int ownerApproved, out IntPtr outJson);

[DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_authorize_rgb_operation_v2_json(
            IntPtr deviceId, int capabilityStateCode, int operationCode,
            int supportedOpsMask, int identityVerified, int protocolVerified,
            int isUnsafeTarget, int conflictGuardClear,
            int sessionExclusiveValid, int ownerApproved,
            int cancelled, int timedOut, out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_driver_center_status_json(out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_diagnostics_report_json(IntPtr cancelToken, out IntPtr outJson);

        [DllImport(NativeDll, CallingConvention = CallingConvention.Cdecl)]
        internal static extern int nrg_validate_zip_file_json(IntPtr zipPath, out IntPtr outJson);
    }

    public static bool IsNativeAvailable()
    {
        try
        {
            return Native.nrg_abi_version() == ExpectedAbiVersion && Native.nrg_install_allowed() == 0;
        }
        catch (DllNotFoundException)
        {
            return false;
        }
        catch (EntryPointNotFoundException)
        {
            return false;
        }
        catch (BadImageFormatException)
        {
            return false;
        }
    }

    public static string? TryPreviewRgbEffectJson(
        string effectId, byte r, byte g, byte b, byte brightness, byte speed,
        int direction, ulong phaseMs, ushort ledCount, out string backendUsed)
    {
        if (!IsNativeAvailable())
        {
            backendUsed = "C#-Fallback";
            return null;
        }
        var effPtr = Marshal.StringToCoTaskMemUTF8(effectId);
        var jsonPtr = IntPtr.Zero;
        try
        {
            var rc = Native.nrg_rgb_preview_effect_json(
                effPtr, r, g, b, brightness, speed, direction, phaseMs, ledCount, out jsonPtr);
            if (rc != 0 || jsonPtr == IntPtr.Zero)
            {
                backendUsed = "C#-Fallback";
                return null;
            }
            backendUsed = "Rust-FFI";
            return Marshal.PtrToStringUTF8(jsonPtr);
        }
        finally
        {
            if (jsonPtr != IntPtr.Zero) Native.nrg_free_cstr(jsonPtr);
            Marshal.ZeroFreeCoTaskMemUTF8(effPtr);
        }
    }

    public static (string Json, string BackendUsed) GetHardwareCapabilityRegistryJsonWithFallback()
    {
        if (!IsNativeAvailable())
        {
            return ("{\"profiles\":[{\"manufacturer\":\"ASUS\",\"model\":\"TUF GAMING B850M-E WIFI\",\"controllerIdentity\":\"UNVERIFIED / NOT CAPTURED\",\"verificationStatus\":\"PENDING CAPTURE\",\"evidenceSource\":\"Official ASUS Spec Sheet\",\"supportedOperations\":[\"Discover\",\"Inspect\",\"Preview\"],\"unsupportedOperations\":[\"SetColor\",\"SetBrightness\",\"SetEffect\",\"StartSynchronization\"],\"knownLimitations\":[\"Controller identity not yet captured; zero-write enforced.\"]}]}", "C#-Fallback");
        }
        var jsonPtr = IntPtr.Zero;
        try
        {
            var rc = Native.nrg_hardware_capability_registry_json(out jsonPtr);
            if (rc != 0 || jsonPtr == IntPtr.Zero)
                return ("{\"profiles\":[]}", "C#-Fallback");
            return (Marshal.PtrToStringUTF8(jsonPtr) ?? "{\"profiles\":[]}", "Rust-FFI");
        }
        finally
        {
            if (jsonPtr != IntPtr.Zero) Native.nrg_free_cstr(jsonPtr);
        }
    }

    public static (string Json, string BackendUsed) GetManufacturerProfilesJsonWithFallback()
    {
        if (!IsNativeAvailable())
            return ("{\"manufacturers\":[]}", "C#-Fallback");
        var jsonPtr = IntPtr.Zero;
        try
        {
            var rc = Native.nrg_manufacturer_profiles_json(out jsonPtr);
            if (rc != 0 || jsonPtr == IntPtr.Zero)
                return ("{\"manufacturers\":[]}", "C#-Fallback");
            return (Marshal.PtrToStringUTF8(jsonPtr) ?? "{\"manufacturers\":[]}", "Rust-FFI");
        }
        finally
        {
            if (jsonPtr != IntPtr.Zero) Native.nrg_free_cstr(jsonPtr);
        }
    }

    public sealed class DiffusedTubeStopDto
    {
        public float Offset { get; set; }
        public byte R { get; set; }
        public byte G { get; set; }
        public byte B { get; set; }
        public byte A { get; set; }
    }

    public sealed class DiffusedTubeFrameDto
    {
        public float CoreHighlightAlpha { get; set; }
        public float ReflectionOpacity { get; set; }
        public float ShadowBlurPx { get; set; }
        public List<DiffusedTubeStopDto> TubeStops { get; set; } = new();
        public List<DiffusedTubeStopDto> FloorGlowStops { get; set; } = new();
    }

    public static DiffusedTubeFrameDto? TryRenderDiffusedTubePreview(
        string effectId,
        string primaryHex,
        double phase,
        double timeSecs,
        int brightnessPct,
        bool powerOn)
    {
        if (!IsNativeAvailable()) return null;
        var jsonPtr = IntPtr.Zero;
        try
        {
            var rc = Native.nrg_render_diffused_tube_preview_json(
                effectId,
                primaryHex,
                (float)phase,
                (float)timeSecs,
                Math.Clamp(brightnessPct, 0, 100),
                powerOn ? 1 : 0,
                out jsonPtr);
            if (rc != 0 || jsonPtr == IntPtr.Zero) return null;
            var json = Marshal.PtrToStringUTF8(jsonPtr);
            if (string.IsNullOrWhiteSpace(json)) return null;
            return JsonSerializer.Deserialize(
                json, RustJsonContext.Default.DiffusedTubeFrameDto);
        }
        catch
        {
            return null;
        }
        finally
        {
            if (jsonPtr != IntPtr.Zero) Native.nrg_free_cstr(jsonPtr);
        }
    }

    /// <summary>
    /// Rust SafeRgbOperationGateway authorization for a real write,
    /// with explicit detect evidence. Fail-closed: if nrg_ffi.dll is
    /// missing or answers badly, the write is refused, never waved
    /// through on the C# gate alone.
    /// </summary>
    public static (bool Authorized, string Reason) AuthorizeRgbWrite(
        string deviceId, int capabilityStateCode, int operationCode,
        int supportedOpsMask, bool identityVerified, bool protocolVerified,
        bool isUnsafeTarget, bool conflictGuardClear,
        bool sessionExclusiveValid, bool ownerApproved)
    {
        IntPtr idPtr = IntPtr.Zero;
        IntPtr jsonPtr = IntPtr.Zero;
        try
        {
            idPtr = Marshal.StringToCoTaskMemUTF8(deviceId);
            var rc = Native.nrg_authorize_rgb_operation_v2_json(
                idPtr, capabilityStateCode, operationCode, supportedOpsMask,
                identityVerified ? 1 : 0, protocolVerified ? 1 : 0,
                isUnsafeTarget ? 1 : 0, conflictGuardClear ? 1 : 0,
                sessionExclusiveValid ? 1 : 0, ownerApproved ? 1 : 0,
                0, 0, out jsonPtr);
            if (jsonPtr == IntPtr.Zero)
                return (false, "Rust safety gateway did not answer " +
                    $"(code {rc}), so nothing was sent.");
            var json = Marshal.PtrToStringUTF8(jsonPtr) ?? "";
            using var doc = JsonDocument.Parse(json);
            var root = doc.RootElement;
            var authorized = root.TryGetProperty("authorized", out var a) &&
                a.ValueKind == JsonValueKind.True;
            var reason = root.TryGetProperty("reason", out var r)
                ? r.GetString() ?? "" : "";
            return (authorized, reason);
        }
        catch (Exception ex) when (ex is DllNotFoundException or
            EntryPointNotFoundException or BadImageFormatException or
            JsonException)
        {
            return (false, "Rust safety gateway unavailable " +
                $"({ex.GetType().Name}), so nothing was sent.");
        }
        finally
        {
            if (jsonPtr != IntPtr.Zero)
            {
                try { Native.nrg_free_cstr(jsonPtr); } catch { }
            }
            if (idPtr != IntPtr.Zero) Marshal.FreeCoTaskMem(idPtr);
        }
    }
}
