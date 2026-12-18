using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Real owner-operation context for a hardware write. There is
/// deliberately no default: every write caller must say whether
/// this is an explicit owner action in this session or a standing
/// owner opt-in the owner switched on in Settings (restore-last,
/// sleep-off, auto-profile). Anything else is refused.
/// </summary>
public sealed record OwnerOperationContext(
    bool OwnerApproved, string Source)
{
    public static OwnerOperationContext Explicit(string source) =>
        new(true, source);
    public static OwnerOperationContext StandingOptIn(string source) =>
        new(true, source);
    public static readonly OwnerOperationContext None =
        new(false, "none");
}

/// <summary>Outcome of a safety gate. Refusal means zero writes.</summary>
public sealed record SafetyDecision(bool Allowed, string? Reason)
{
    public static SafetyDecision Allow() => new(true, null);
    public static SafetyDecision Refuse(string reason) => new(false, reason);
}

/// <summary>
/// Absolute safety gates, checked in the service layer before any
/// command reaches the engine, so no page (or future caller) can
/// bypass them:
///
/// - Detection is not controllability. Only channels/drivers the
///   engine explicitly authorised may receive commands.
/// - A reported conflict (safe mode) pauses every lighting write;
///   ownership is never seized and no other program is closed,
///   killed or overridden from here.
/// - EXPERIMENTAL drivers need per-device owner-present
///   confirmation AND explicit opt-in, every time.
/// - PENDING CAPTURE and BLOCKED drivers (including the MS68
///   keyboard and Model O mouse) receive zero writes, always.
/// - No guessed packets, registers or effect names: only exact
///   engine-reported names are sent, with no silent substitution
///   and no silent fallback to another effect/device/channel.
/// - Oversize input (LED counts, frames) is
///   refused whole, never truncated to fit.
/// - Firmware flashing, RAM/SPD writes, GPU writes and fan/pump or
///   unrelated peripheral configuration are disabled; there is no
///   command for them in this layer at all.
/// </summary>
public static class SafetyGate
{
    /// <summary>Hard LED ceiling per header; above it is refused.</summary>
    public const int MaxLedsPerHeader = 120;

    public const bool FirmwareFlashingEnabled = false;
    public const bool RamSpdWritesEnabled = false;
    public const bool GpuWritesEnabled = false;
    public const bool FanPumpConfigEnabled = false;
    public const bool PeripheralConfigEnabled = false;

    /// <summary>
    /// The one physically verified controller: ASUS TUF GAMING
    /// B850M-E WIFI motherboard LED controller, USB HID
    /// 0B05:19AF. A VERIFIED label on any other identity is not
    /// trusted for a write from this layer, whatever a report
    /// claims; the engine re-checks the exact identity as well.
    /// </summary>
    public const string VerifiedVid = "0B05";
    public const string VerifiedPid = "19AF";

    /// <summary>Normalise a reported USB id to 4-digit hex, or null.</summary>
    public static string? NormalizeUsbId(string? id)
    {
        if (string.IsNullOrWhiteSpace(id)) return null;
        var text = id.Trim();
        if (text.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
            text = text[2..];
        if (text.Length is < 1 or > 4 ||
            !int.TryParse(text,
                System.Globalization.NumberStyles.HexNumber,
                System.Globalization.CultureInfo.InvariantCulture,
                out var value) ||
            value <= 0 || value > 0xFFFF)
            return null;
        return value.ToString("X4",
            System.Globalization.CultureInfo.InvariantCulture);
    }

    private static bool IsVerifiedController(DriverInfo driver) =>
        string.Equals((driver.State ?? "").Trim(), "VERIFIED",
            StringComparison.OrdinalIgnoreCase) &&
        driver.Present && driver.Active &&
        NormalizeUsbId(driver.Vid) == VerifiedVid &&
        NormalizeUsbId(driver.Pid) == VerifiedPid;

    private static string NormalizeModel(string? value)
    {
        var text = (value ?? "").Trim().ToUpperInvariant();
        text = text.Replace("ASUSTEK COMPUTER INC.", "ASUS")
                   .Replace("ASUSTEK", "ASUS");
        text = string.Join(" ", text.Split(
            new[] { ' ', '\t', '-', '_' },
            StringSplitOptions.RemoveEmptyEntries));
        if (text.StartsWith("ASUS ", StringComparison.Ordinal))
            text = text[5..].Trim();
        return text;
    }

    /// <summary>
    /// Exact-model identity from independent baseboard evidence:
    /// manufacturer ASUS/ASUSTeK AND model TUF GAMING B850M-E WIFI.
    /// VID/PID 0B05:19AF alone never proves this board.
    /// </summary>
    public static bool HasExactMotherboardIdentity(DetectResult? detect)
    {
        if (detect is null) return false;
        var manufacturer = NormalizeModel(detect.MotherboardManufacturer);
        var model = NormalizeModel(detect.MotherboardModel);
        var name = NormalizeModel(detect.MotherboardName);
        var makerOk = manufacturer is "ASUS" or "" &&
            (name.StartsWith("TUF GAMING B850M E WIFI", StringComparison.Ordinal) ||
             model == "TUF GAMING B850M E WIFI");
        // A reported non-ASUS manufacturer is a hard mismatch.
        if (manufacturer.Length > 0 && manufacturer != "ASUS")
            return false;
        return makerOk &&
            (model == "TUF GAMING B850M E WIFI" ||
             name == "TUF GAMING B850M E WIFI");
    }

    /// <summary>
    /// Protocol evidence, separate from identity: controller
    /// firmware reported, engine effects reported, and every
    /// requested channel engine-authorised + header-controllable.
    /// </summary>
    public static bool HasProtocolEvidence(
        DetectResult? detect, IReadOnlyList<string> channels)
    {
        if (detect is null || string.IsNullOrWhiteSpace(detect.Firmware))
            return false;
        if (detect.Effects.Count == 0 || channels.Count == 0)
            return false;
        var authorised = CapabilityModel.EnabledChannels(detect);
        return channels.All(c =>
            authorised.Contains(c, StringComparer.Ordinal) &&
            detect.Headers.Any(h =>
                string.Equals(h.Key, c, StringComparison.Ordinal) &&
                h.Controllable));
    }

    /// <summary>
    /// True only when the last detect reported the exact verified
    /// controller present and active. Channel writes additionally
    /// need the engine-authorised channel list; neither alone is
    /// enough.
    /// </summary>
    public static bool HasVerifiedController(DetectResult? detect) =>
        detect is not null &&
        HasExactMotherboardIdentity(detect) &&
        detect.Drivers.Any(IsVerifiedController);

    /// <summary>
    /// Zones/channels that never receive a lighting write from
    /// here: 12V RGB (detection-only, no verified write), fan or
    /// pump zones, and RAM/GPU/peripheral channels. Refused whole,
    /// never remapped to a similar-looking zone.
    /// </summary>
    public static bool IsBlockedZone(string? zone)
    {
        if (string.IsNullOrWhiteSpace(zone)) return true;
        var z = zone.Trim().ToLowerInvariant()
            .Replace('_', '-').Replace(' ', '-');
        return z.Contains("12v") || z.Contains("fan") ||
               z.Contains("pump") || z is "ram" or "gpu" ||
               z.StartsWith("ram-") || z.StartsWith("gpu-") ||
               z.Contains("peripheral") || z.Contains("smbus") ||
               z.Contains("spd") || z.Contains("i2c");
    }

    /// <summary>
    /// Channel names the verified controller path may drive:
    /// onboard plus the engine-reported ARGB headers (topology
    /// bound argb1..argb4, matching the engine). Anything else is
    /// refused rather than guessed at.
    /// </summary>
    public static bool IsVerifiedChannelName(string channel)
    {
        var c = channel.Trim().ToLowerInvariant();
        return c == "onboard" ||
               c is "argb1" or "argb2" or "argb3" or "argb4";
    }

    /// <summary>
    /// Devices that stay zero-write until a hardware capture exists,
    /// whatever label a future report might attach to them.
    /// </summary>
    private static bool IsPendingCaptureDevice(DriverInfo driver)
    {
        var id = (driver.Id ?? "").ToLowerInvariant();
        var name = (driver.Name ?? "").Trim();
        return id.Contains("ms68") || id.Contains("model-o") ||
               id.Contains("model_o") || id.Contains("razer") ||
               NormalizeUsbId(driver.Vid) == "1532" ||
               name.Contains("MS68", StringComparison.OrdinalIgnoreCase) ||
               name.Contains("Model O", StringComparison.OrdinalIgnoreCase) ||
               name.Contains("Razer", StringComparison.OrdinalIgnoreCase) ||
               id is "ram" or "gpu" ||
               name.StartsWith("RAM ", StringComparison.OrdinalIgnoreCase) ||
               name.StartsWith("GPU ", StringComparison.OrdinalIgnoreCase);
    }

    /// <summary>Gate for a channel lighting write (apply/off/restore/profile).</summary>
    public static SafetyDecision ChannelWrite(
        DetectResult? detect, IReadOnlyList<string>? channels,
        OwnerOperationContext ownerContext)
    {
        if (ownerContext is null || !ownerContext.OwnerApproved ||
            string.IsNullOrWhiteSpace(ownerContext.Source) ||
            ownerContext.Source == "none")
            return SafetyDecision.Refuse(
                "No owner-initiated operation context was supplied, " +
                "so nothing was sent.");
        if (detect is null || detect.BackendUnavailable || !detect.Ok)
            return SafetyDecision.Refuse(
                "The Neuro Engine is unavailable, so nothing was sent.");
        if (detect.SafeMode)
            return SafetyDecision.Refuse(
                "Safe mode is on: another lighting program may be " +
                "controlling this device, so lighting commands are " +
                "paused and nothing was sent.");
        if (!detect.ControllerPresent)
            return SafetyDecision.Refuse(
                "No supported controller was detected, so nothing was sent.");
        if (!HasVerifiedController(detect))
            return SafetyDecision.Refuse(
                "The exact verified controller (ASUS TUF GAMING " +
                "B850M-E WIFI, USB HID 0B05:19AF) was not reported " +
                "present and active, so nothing was sent. " +
                "Detection alone never authorises a write.");
        if (channels is null || channels.Count == 0)
            return SafetyDecision.Refuse(
                "No channel was selected, so nothing was sent.");
        if (channels.Distinct(StringComparer.Ordinal).Count() != channels.Count)
            return SafetyDecision.Refuse(
                "The channel list contains duplicates, so nothing was sent.");
        var authorised = CapabilityModel.EnabledChannels(detect);
        var unauthorised = channels
            .Where(c => !authorised.Contains(c, StringComparer.Ordinal))
            .ToList();
        if (unauthorised.Count > 0)
            return SafetyDecision.Refuse(
                "Only zones the Neuro Engine authorised can be " +
                "controlled, so nothing was sent.");
        if (channels.Any(c => IsBlockedZone(c) ||
                              !IsVerifiedChannelName(c)))
            return SafetyDecision.Refuse(
                "That channel is not a verified onboard/ARGB " +
                "channel (12V, RAM, GPU, fan/pump and peripheral " +
                "channels are never written), so nothing was sent.");
        // Final gate: the Rust SafeRgbOperationGateway authorizes
        // the actual write with this detect's evidence (exact
        // verified controller identity, no conflict/safe mode,
        // engine session present, owner-initiated operation).
        // Fail-closed if the Rust gateway cannot answer.
        var (authorized, reason) = RustCoreBridge.AuthorizeRgbWrite(
            deviceId: $"usb:{VerifiedVid}:{VerifiedPid}",
            capabilityStateCode: 0, // Verified
            operationCode: 6, // SetEffect
            supportedOpsMask: (1 << 4) | (1 << 5) | (1 << 6),
            identityVerified: HasExactMotherboardIdentity(detect) &&
                detect!.Drivers.Any(IsVerifiedController),
            protocolVerified: HasProtocolEvidence(detect, channels),
            isUnsafeTarget: channels.Any(IsBlockedZone),
            conflictGuardClear: !detect.SafeMode,
            sessionExclusiveValid: detect.ControllerPresent &&
                !detect.SafeMode,
            ownerApproved: ownerContext.OwnerApproved);
        if (!authorized)
            return SafetyDecision.Refuse(
                "Rust safety gateway refused the write: " +
                (string.IsNullOrWhiteSpace(reason)
                    ? "not authorized." : reason) +
                " Nothing was sent.");
        return SafetyDecision.Allow();
    }

    /// <summary>Gate for the effect name, colour and numeric ranges of a write.</summary>
    public static SafetyDecision EffectWrite(
        DetectResult? detect, string? backendEffect, string? colour,
        int brightness, int speed)
    {
        if (!EffectRegistry.IsReportedEffectName(backendEffect, detect?.Effects))
            return SafetyDecision.Refuse(
                "The Neuro Engine does not offer this effect on this " +
                "hardware, so it was not sent under a guessed name.");
        if (colour is not null && !EffectRegistry.IsValidColour(colour))
            return SafetyDecision.Refuse(
                "The colour is not a valid #RRGGBB value, so nothing was sent.");
        return Ranges(brightness, speed);
    }

    private static SafetyDecision Ranges(int brightness, int speed)
    {
        if (brightness is < 0 or > 100)
            return SafetyDecision.Refuse(
                "Brightness is outside 0-100, so nothing was sent.");
        if (speed is < 0 or > 100)
            return SafetyDecision.Refuse(
                "Speed is outside 0-100, so nothing was sent.");
        return SafetyDecision.Allow();
    }

    /// <summary>Advanced colour values must be in range; never clamped silently.</summary>
    public static SafetyDecision ColourEngineValues(AppState s) =>
        ColourEngineValues(s.HueShift, s.ColourSaturation,
            s.ColourLightness, s.Gamma, s.RedGain, s.GreenGain,
            s.BlueGain);

    /// <summary>Same gate for an explicit look (power-on restore
    /// of the last confirmed look, which may differ from the
    /// current draft). The values checked are the values sent.</summary>
    public static SafetyDecision ColourEngineValues(
        int hueShift, int saturation, int lightness, int gamma,
        int redGain, int greenGain, int blueGain)
    {
        // Exactly the UI/profile-document contract, so the
        // preview the user saw is the payload that is sent:
        // hue 0-360, saturation/lightness 0-100, gamma and
        // gains 50-150. Wider values are refused, not clamped.
        if (hueShift is < 0 or > 360 ||
            saturation is < 0 or > 100 ||
            lightness is < 0 or > 100 ||
            gamma is < 50 or > 150 ||
            redGain is < 50 or > 150 ||
            greenGain is < 50 or > 150 ||
            blueGain is < 50 or > 150)
            return SafetyDecision.Refuse(
                "An advanced colour value is out of range, so nothing was sent.");
        return SafetyDecision.Allow();
    }

    /// <summary>
    /// Gate for a per-driver write. The driver must be one the
    /// engine itself reported in the last detect; an unknown id is
    /// refused. PENDING CAPTURE / BLOCKED / detected-only drivers
    /// are zero-write. EXPERIMENTAL and COMPATIBLE are also
    /// zero-write; confirmation never promotes a device.
    /// </summary>
    public static SafetyDecision DriverWrite(
        DetectResult? detect, string? driverId, string? zoneId,
        bool ownerPresentConfirmed, bool experimentalOptIn, int ledCount)
    {
        if (detect is null || detect.BackendUnavailable || !detect.Ok)
            return SafetyDecision.Refuse(
                "The Neuro Engine is unavailable, so nothing was sent.");
        if (detect.SafeMode)
            return SafetyDecision.Refuse(
                "Safe mode is on, so lighting commands are paused " +
                "and nothing was sent.");
        var driver = detect.Drivers.FirstOrDefault(d =>
            string.Equals(d.Id, driverId, StringComparison.Ordinal));
        if (driver is null)
            return SafetyDecision.Refuse(
                "This driver was not reported by the Neuro Engine, " +
                "so nothing was sent.");
        if (IsPendingCaptureDevice(driver))
            return SafetyDecision.Refuse(
                "This device is PENDING CAPTURE: it is detected only " +
                "and no commands are sent to it.");
        // Family-based zero-write, whatever the display name/state:
        // RAM, GPU and peripherals are detection-only here.
        var family = (driver.Family ?? "").Trim().ToLowerInvariant();
        if (family is "ram" or "memory" or "gpu" or "graphics" or
            "peripheral" or "peripherals" or "keyboard" or "mouse" or
            "headset" or "headphones" or "mousepad")
            return SafetyDecision.Refuse(
                "RAM, GPU and peripheral lighting are detection-only " +
                "here (PENDING CAPTURE / BLOCKED), so nothing was sent.");
        var state = (driver.State ?? "").Trim().ToUpperInvariant();
        if (state is "PENDING CAPTURE" or "BLOCKED")
            return SafetyDecision.Refuse(
                $"This driver is {state}: no commands are sent to it.");
        if (state is not "VERIFIED")
            return SafetyDecision.Refuse(
                "This driver is detected only, so no commands are sent to it.");
        if (!driver.Present)
            return SafetyDecision.Refuse(
                "This device is not present, so nothing was sent.");
        if (!driver.Active)
            return SafetyDecision.Refuse(
                "This driver is not active right now, so nothing was sent.");
        if (string.IsNullOrWhiteSpace(zoneId) ||
            !driver.Zones.Contains(zoneId, StringComparer.Ordinal))
            return SafetyDecision.Refuse(
                "That zone was not reported for this driver, so nothing was sent.");
        if (IsBlockedZone(zoneId))
            return SafetyDecision.Refuse(
                "That zone is never written from here (12V RGB is " +
                "detection-only and fan/pump, RAM and GPU zones " +
                "are blocked), so nothing was sent.");
        // Exact identity is mandatory for every driver write: a
        // catalogue row without a real VID/PID can never be the
        // device on this PC.
        if (NormalizeUsbId(driver.Vid) is null ||
            NormalizeUsbId(driver.Pid) is null)
            return SafetyDecision.Refuse(
                "This driver has no exact USB identity reported, " +
                "so nothing was sent.");
        if (state == "VERIFIED" &&
            string.Equals((driver.Family ?? "").Trim(), "motherboard",
                StringComparison.OrdinalIgnoreCase))
            // Established protocol: the verified motherboard uses
            // the channel apply command; driver-apply is refused
            // by the engine for it, so it is refused here first.
            return SafetyDecision.Refuse(
                "Verified motherboard lighting is applied through " +
                "its onboard/ARGB channels, not driver-apply, so " +
                "nothing was sent.");
        if (state == "VERIFIED" && !IsVerifiedController(driver))
            return SafetyDecision.Refuse(
                "Only the exact verified controller (USB HID " +
                "0B05:19AF) may receive a VERIFIED write, so " +
                "nothing was sent.");
        if (ledCount < 0 || ledCount > MaxLedsPerHeader)
            return SafetyDecision.Refuse(
                $"LED count is outside 0-{MaxLedsPerHeader}; the " +
                "oversize frame was refused, not truncated.");
        return SafetyDecision.Allow();
    }

    /// <summary>
    /// Gate for a per-header LED-count write (set-led-count, the
    /// command evidenced in the Electron protocol and the bundled
    /// engine). Exactly one header, an ARGB header the engine
    /// reported with a maxLeds ceiling, authorised and controllable,
    /// count 1..min(maxLeds, 120). Anything else is refused whole;
    /// the count is never clamped into range silently.
    /// </summary>
    public static SafetyDecision LedCountWrite(
        DetectResult? detect, string? channel, int count,
        OwnerOperationContext ownerContext)
    {
        if (ownerContext is null || !ownerContext.OwnerApproved ||
            string.IsNullOrWhiteSpace(ownerContext.Source) ||
            ownerContext.Source == "none")
            return SafetyDecision.Refuse(
                "No owner-initiated operation context was supplied, " +
                "so nothing was sent.");
        if (detect is null || detect.BackendUnavailable || !detect.Ok)
            return SafetyDecision.Refuse(
                "The Neuro Engine is unavailable, so nothing was sent.");
        if (detect.SafeMode)
            return SafetyDecision.Refuse(
                "Safe mode is on: lighting commands are paused and " +
                "nothing was sent.");
        if (!detect.ControllerPresent)
            return SafetyDecision.Refuse(
                "No supported controller was detected, so nothing was sent.");
        if (!HasVerifiedController(detect))
            return SafetyDecision.Refuse(
                "The exact verified controller (USB HID " +
                "0B05:19AF) was not reported present and active, " +
                "so nothing was sent.");
        var header = detect.Headers.FirstOrDefault(h =>
            string.Equals(h.Key, channel, StringComparison.Ordinal));
        if (header is null)
            return SafetyDecision.Refuse(
                "That header was not reported by the Neuro Engine, " +
                "so nothing was sent.");
        if (!IsVerifiedChannelName(header.Key) ||
            header.Key.Equals("onboard", StringComparison.OrdinalIgnoreCase))
            return SafetyDecision.Refuse(
                "LED count can only be set on an ARGB header, so " +
                "nothing was sent.");
        if (header.MaxLeds is not { } maxLeds || maxLeds < 1)
            return SafetyDecision.Refuse(
                "The Neuro Engine did not report an LED limit for " +
                "this header, so nothing was sent.");
        if (!header.Controllable ||
            !CapabilityModel.EnabledChannels(detect)
                .Contains(header.Key, StringComparer.Ordinal))
            return SafetyDecision.Refuse(
                "Only zones the Neuro Engine authorised can be " +
                "controlled, so nothing was sent.");
        var ceiling = Math.Min(maxLeds, MaxLedsPerHeader);
        if (count < 1 || count > ceiling)
            return SafetyDecision.Refuse(
                $"LED count must be 1-{ceiling} on this header; " +
                "the out-of-range count was refused, not clamped.");
        return SafetyDecision.Allow();
    }

    /// <summary>
    /// Profile names are plain labels: non-empty, bounded, and free
    /// of path separators or control characters, so a name can never
    /// become a path on either side of the engine protocol.
    /// </summary>
    public static SafetyDecision ProfileName(string? name)
    {
        if (string.IsNullOrWhiteSpace(name))
            return SafetyDecision.Refuse("Give the profile a name first.");
        if (name.Trim().Length > 64)
            return SafetyDecision.Refuse(
                "Profile names may be at most 64 characters.");
        if (!SafePath.IsSafeName(name))
            return SafetyDecision.Refuse(
                "Profile names cannot contain path, traversal, " +
                "reserved-name or control characters.");
        return SafetyDecision.Allow();
    }
}
