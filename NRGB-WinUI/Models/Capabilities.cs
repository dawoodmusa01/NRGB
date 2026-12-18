namespace NrgbWinUI.Models;

/// <summary>
/// UI-facing capability for one device/driver row, derived only
/// from the backend report. Detection is not controllability:
/// <see cref="Enabled"/> is true only for a present, active driver
/// the engine marked VERIFIED, or EXPERIMENTAL with the per-device
/// owner confirmation and opt-in still to be collected. Every
/// other state is disabled with the reason shown to the user.
/// </summary>
public sealed record DeviceCapability(
    string Id,
    string Name,
    string State,
    bool Present,
    bool Enabled,
    bool RequiresOwnerConfirmation,
    string StatusLabel);

/// <summary>
/// A capability that is permanently disabled in this app, with the
/// reason. These are never offered as working controls and no code
/// path sends them to the engine: firmware flashing, RAM/SPD writes,
/// GPU writes, and fan/pump or unrelated peripheral configuration.
/// </summary>
public sealed record DisabledCapability(string Id, string Label, string Reason);

/// <summary>
/// Builds the UI-facing capability model from one backend detect
/// report. This is the only place enabled/disabled is decided for
/// effects and devices, so the UI can never offer a control the
/// backend did not authorise.
/// </summary>
public static class CapabilityModel
{
    /// <summary>Permanently disabled capabilities, always shown honestly.</summary>
    public static IReadOnlyList<DisabledCapability> PermanentlyDisabled { get; } = new[]
    {
        new DisabledCapability("firmware-flashing", "Firmware flashing",
            "Disabled. This app never flashes firmware."),
        new DisabledCapability("ram-spd-write", "RAM lighting control",
            "Detected only. RAM/SPD writes are disabled for safety."),
        new DisabledCapability("gpu-write", "GPU lighting control",
            "Detected only. GPU writes are disabled for safety."),
        new DisabledCapability("fan-pump-config", "Fan / pump configuration",
            "Not offered. This app does not configure fans or pumps."),
        new DisabledCapability("peripheral-config", "Peripheral configuration",
            "Not offered. Only lighting the engine authorised can be controlled.")
    };

    public static IReadOnlyList<EffectCapability> Effects(DetectResult? detect) =>
        EffectRegistry.Capabilities(
            detect is { BackendUnavailable: false } ? detect.Effects : null);

    public static EffectCapability Effect(DetectResult? detect, EffectId id) =>
        EffectRegistry.Capability(id,
            detect is { BackendUnavailable: false } ? detect.Effects : null);

    /// <summary>
    /// Channels the UI may enable: exactly the engine-authorised
    /// controllable channels, and only while no conflict/safe mode
    /// is reported and the controller is present.
    /// </summary>
    public static IReadOnlyList<string> EnabledChannels(DetectResult? detect)
    {
        if (detect is null || !detect.Ok || detect.BackendUnavailable ||
            detect.SafeMode || !detect.ControllerPresent)
            return Array.Empty<string>();
        return detect.ControllableChannels
            .Where(c => !string.IsNullOrWhiteSpace(c) &&
                        NrgbWinUI.Services.SafetyGate.IsVerifiedChannelName(c) &&
                        !NrgbWinUI.Services.SafetyGate.IsBlockedZone(c))
            .Distinct(StringComparer.Ordinal)
            .ToList();
    }

    public static bool ChannelEnabled(DetectResult? detect, string channel) =>
        EnabledChannels(detect).Contains(channel, StringComparer.Ordinal);

    public static DeviceCapability Device(DriverInfo driver)
    {
        var state = (driver.State ?? "").Trim().ToUpperInvariant();
        if (!driver.Present)
            return new DeviceCapability(driver.Id, driver.Name, state,
                Present: false, Enabled: false,
                RequiresOwnerConfirmation: false,
                StatusLabel: "Not detected — control disabled");
        return state switch
        {
            // VERIFIED enables a control only for the exact
            // physically verified controller identity. A
            // VERIFIED label on any other identity is displayed
            // as detected-only; SafetyGate re-checks the same
            // identity before any write (independent gate).
            "VERIFIED" when driver.Active && driver.Zones.Count > 0 &&
                IsVerifiedIdentity(driver) =>
                new DeviceCapability(driver.Id, driver.Name, state,
                    Present: true, Enabled: true,
                    RequiresOwnerConfirmation: false,
                    StatusLabel: "VERIFIED"),
            "VERIFIED" =>
                new DeviceCapability(driver.Id, driver.Name, state,
                    Present: true, Enabled: false,
                    RequiresOwnerConfirmation: false,
                    StatusLabel: "Detected only — not the verified " +
                        "controller (ASUS TUF GAMING B850M-E WIFI, " +
                        "USB HID 0B05:19AF), control disabled"),
            "EXPERIMENTAL" when driver.Active && driver.Zones.Count > 0 =>
                new DeviceCapability(driver.Id, driver.Name, state,
                    Present: true, Enabled: true,
                    RequiresOwnerConfirmation: true,
                    StatusLabel: "EXPERIMENTAL — owner confirmation and opt-in required"),
            "PENDING CAPTURE" =>
                new DeviceCapability(driver.Id, driver.Name, state,
                    Present: true, Enabled: false,
                    RequiresOwnerConfirmation: false,
                    StatusLabel: "PENDING CAPTURE — detected only, no commands are sent"),
            "BLOCKED" =>
                new DeviceCapability(driver.Id, driver.Name, state,
                    Present: true, Enabled: false,
                    RequiresOwnerConfirmation: false,
                    StatusLabel: "BLOCKED — control disabled for safety"),
            _ =>
                new DeviceCapability(driver.Id, driver.Name, state,
                    Present: true, Enabled: false,
                    RequiresOwnerConfirmation: false,
                    StatusLabel: "Detected only — control disabled")
        };
    }

    /// <summary>The one verified identity, normalised exactly
    /// as SafetyGate normalises it (duplicated constants, not a
    /// shared mutable flag: each layer checks independently).</summary>
    public static bool IsVerifiedIdentity(DriverInfo driver)
    {
        static string? Norm(string? id)
        {
            if (string.IsNullOrWhiteSpace(id)) return null;
            var text = id.Trim();
            if (text.StartsWith("0x",
                    StringComparison.OrdinalIgnoreCase))
                text = text[2..];
            return int.TryParse(text,
                       System.Globalization.NumberStyles.HexNumber,
                       System.Globalization.CultureInfo.InvariantCulture,
                       out var value) && value is > 0 and <= 0xFFFF
                ? value.ToString("X4",
                    System.Globalization.CultureInfo.InvariantCulture)
                : null;
        }
        return Norm(driver.Vid) == "0B05" && Norm(driver.Pid) == "19AF";
    }

    public static IReadOnlyList<DeviceCapability> Devices(DetectResult? detect) =>
        detect is null
            ? Array.Empty<DeviceCapability>()
            : detect.Drivers.Select(Device).ToList();

    /// <summary>
    /// Board profiles and adapters are catalogue information only.
    /// They are never enabled from the profile alone, however the
    /// engine labelled them, until the exact controller on this PC
    /// is physically verified and reported as a controllable channel.
    /// </summary>
    public static bool CatalogueEntryEnabled(BoardProfileInfo profile) => false;

    public static bool CatalogueEntryEnabled(AdapterInfo adapter) => false;
}

/// <summary>
/// One dynamically generated control for one device. The UI builds
/// exactly these controls: enabled only where the backend
/// capability allows, disabled with the reason everywhere else.
/// No control exists for a capability the device does not have.
/// </summary>
public sealed record DeviceControl(
    string Id,
    string Label,
    bool Enabled,
    string Reason);

/// <summary>
/// Device-specific, capability-driven control generation. A
/// VERIFIED motherboard gets effect/colour/brightness/
/// speed/zone controls bounded by the engine-reported effects; an
/// EXPERIMENTAL driver additionally gets owner-confirmation and
/// opt-in controls and its Apply stays disabled until both are
/// given; PENDING CAPTURE / BLOCKED / detected-only devices
/// (MS68, Model O, RAM, GPU) get no enabled lighting control at
/// all. Firmware, fan/pump and peripheral configuration controls
/// are never generated.
/// </summary>
public static class DeviceControls
{
    public static IReadOnlyList<DeviceControl> ForDriver(
        DetectResult? detect, DriverInfo driver,
        bool ownerPresentConfirmed = false,
        bool experimentalOptIn = false)
    {
        var capability = CapabilityModel.Device(driver);
        var controls = new List<DeviceControl>();
        if (!capability.Enabled)
        {
            controls.Add(new DeviceControl("apply", "Apply", false,
                capability.StatusLabel));
            return controls;
        }

        var effects = CapabilityModel.Effects(detect);
        var anyEffect = effects.Any(e => e.Enabled);
        var colour = effects.Any(e => e.Enabled &&
            e.Definition.ColourSource == EffectColourSource.PickedColour);
        controls.Add(new DeviceControl("effect", "Effect", anyEffect,
            anyEffect ? "Engine-reported effects only"
                      : "No effect reported by the Neuro Engine"));
        controls.Add(new DeviceControl("colour", "Colour", colour,
            colour ? "Picked-colour effects reported"
                   : "No picked-colour effect reported"));
        controls.Add(new DeviceControl("brightness", "Brightness",
            anyEffect, "Bounded 0-100"));
        controls.Add(new DeviceControl("speed", "Speed",
            effects.Any(e => e.Enabled && e.Definition.UsesSpeed),
            "Only for effects that use speed"));
        controls.Add(new DeviceControl("zones", "Zones",
            driver.Zones.Count > 0,
            driver.Zones.Count > 0
                ? "Engine-reported zones only"
                : "No zone reported for this driver"));

        if (capability.RequiresOwnerConfirmation)
        {
            controls.Add(new DeviceControl("owner-confirmation",
                "Owner present confirmation", true,
                "Required for EXPERIMENTAL drivers, per device"));
            controls.Add(new DeviceControl("experimental-opt-in",
                "Experimental opt-in", true,
                "Required for EXPERIMENTAL drivers, per device"));
            var ready = ownerPresentConfirmed && experimentalOptIn;
            controls.Add(new DeviceControl("apply", "Apply", ready,
                ready ? "Both confirmations given for this device"
                      : "Owner confirmation and opt-in required first"));
        }
        else
        {
            controls.Add(new DeviceControl("apply", "Apply", anyEffect,
                capability.StatusLabel));
        }
        return controls;
    }

    /// <summary>
    /// Controls for a detected-only category row (RAM, GPU, MS68,
    /// Model O, catalogue entries): present for honest display,
    /// every lighting control disabled with its reason.
    /// </summary>
    public static IReadOnlyList<DeviceControl> ForDetectedOnly(
        string category) => new[]
    {
        new DeviceControl("apply", "Apply", false,
            category switch
            {
                "ram" => "RAM is detected only; RAM/SPD writes are disabled",
                "gpu" => "GPU is detected only; GPU writes are disabled",
                "keyboard" => "PENDING CAPTURE — no commands are sent",
                "mouse" => "PENDING CAPTURE — no commands are sent",
                _ => "Detected only — control disabled"
            })
    };
}
