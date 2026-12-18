namespace NrgbWinUI.Models;

public enum NavId { Home, LightingStudio, Compatibility, Settings, About }

public enum EffectId
{
    RainbowWave, Static, Breathing, SpectrumCycle,
    Comet,
    // Preview-only unless the engine reports the exact name:
    // selectable for preview, never sent under a guessed name and
    // never silently substituted with another effect.
    Aurora, Plasma, Fire, Ocean,
    // v2.0 new effects (own names/design, engine-reported backend
    // names wave/chase/spectrum-breathing/spectrum-chase).
    // Appended so saved look/profile ordinals never shift.
    SilkWave, StarChase, RainbowBreath, PrismChase,
    // Own effects added with smooth sine/envelope math.
    AuroraDrift, MeteorRain, OceanPulse,
    Nebula, CometTail, EmberGlow, CrystalRain, SolarFlare, ForestMist, VelvetNight
}

public sealed class HeaderInfo
{
    public string Key { get; set; } = "";
    public string Label { get; set; } = "";
    public bool Controllable { get; set; }
    public string Status { get; set; } = "";
    /// <summary>LEDs configured on this header, as the engine
    /// reported (configuredLeds); null when not reported.</summary>
    public int? ConfiguredLeds { get; set; }
    /// <summary>Header LED ceiling as the engine reported
    /// (maxLeds); null when not reported. The LED-count input is
    /// offered only when this is present.</summary>
    public int? MaxLeds { get; set; }
}

public sealed class DriverInfo
{
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string Family { get; set; } = "";
    public string? Vid { get; set; }
    public string? Pid { get; set; }
    public bool Present { get; set; }
    /// <summary>VERIFIED | EXPERIMENTAL | PENDING CAPTURE | BLOCKED</summary>
    public string State { get; set; } = "";
    public bool Active { get; set; }
    public string Note { get; set; } = "";
    public List<string> Zones { get; set; } = new();
}

public sealed class NamedDevice
{
    public string Name { get; set; } = "";
    public string Detail { get; set; } = "";
    public bool Present { get; set; }
    /// <summary>Engine-reported category (motherboard/ram/keyboard/
    /// mouse/headset/mousepad/gpu); empty when not reported. UI
    /// grouping must use this, never guess from the display name:
    /// "Bloody MS68" and "Glorious Model O" contain neither
    /// "keyboard" nor "mouse".</summary>
    public string Category { get; set; } = "";
    /// <summary>Engine status word verbatim (VERIFIED / DETECTED
    /// ONLY / PENDING CAPTURE / BLOCKED ...).</summary>
    public string Status { get; set; } = "";
}

/// <summary>
/// A board profile from the engine's universal catalogue. Profiles come
/// from published specifications: COMPATIBLE is not VERIFIED, and no
/// command is sent to these boards until the exact controller is
/// physically verified. Nothing here is invented by the UI.
/// </summary>
public sealed class BoardProfileInfo
{
    public string Id { get; set; } = "";
    public string Manufacturer { get; set; } = "";
    public string Model { get; set; } = "";
    public string ControllerType { get; set; } = "";
    public int? ArgbHeaders { get; set; }
    public int? Rgb12vHeaders { get; set; }
    public int? OnboardZones { get; set; }
    public string Protocol { get; set; } = "";
    public string Status { get; set; } = "NOT VERIFIED";
    public bool Controllable { get; set; }
    public bool PhysicalTestVerified { get; set; }
    public string Note { get; set; } = "";
}

/// <summary>
/// An independent vendor adapter from the universal catalogue.
/// Detection is not controllability; the status word is the engine's.
/// </summary>
public sealed class AdapterInfo
{
    public string Id { get; set; } = "";
    public string Vendor { get; set; } = "";
    public string Ecosystem { get; set; } = "";
    public string Status { get; set; } = "NOT VERIFIED";
    public bool Detection { get; set; }
    public bool Controllable { get; set; }
    public string Protocol { get; set; } = "";
    public string Note { get; set; } = "";
}

/// <summary>One label/value row of a diagnostics answer, verbatim.</summary>
public sealed record DiagnosticRow(string Label, string Value);

/// <summary>
/// What one diagnostics command (status / conflicts / capabilities /
/// release ownership) actually answered. Rows are built only from
/// fields the engine sent; an absent answer stays an honest error.
/// </summary>
public sealed class DiagnosticResult
{
    public bool Ok { get; set; }
    public string? Error { get; set; }
    public List<DiagnosticRow> Rows { get; set; } = new();
    public bool BackendUnavailable { get; set; }
}

/// <summary>What the real Neuro Engine reported. Nothing here is invented.</summary>
public sealed class DetectResult
{
    public bool Ok { get; set; }
    public bool BackendUnavailable { get; set; }
    public bool ControllerPresent { get; set; }
    /// <summary>Engine-reported version string (the Neuro Engine
    /// build, not Native branding and not controller firmware);
    /// empty when not reported.</summary>
    public string Version { get; set; } = "";
    /// <summary>
    /// Controller firmware string exactly as the engine reported it
    /// in the detect reply ("firmware"), or null when it reported
    /// none. Exposed for the About page: show it only when present,
    /// never invent one. (Pass 4: About page wiring is the other
    /// worker's edit; this property + ParseDetect are the source.)
    /// </summary>
    public string? Firmware { get; set; }
    public List<string> ControllableChannels { get; set; } = new();
    public List<HeaderInfo> Headers { get; set; } = new();
    public List<DriverInfo> Drivers { get; set; } = new();
    public List<NamedDevice> Devices { get; set; } = new();
    /// <summary>Universal catalogue, as reported by the engine.</summary>
    public List<BoardProfileInfo> BoardProfiles { get; set; } = new();
    public List<AdapterInfo> Adapters { get; set; } = new();
    /// <summary>Total installed RAM in GB, when the engine reported it.</summary>
    public double? RamTotalGb { get; set; }
    /// <summary>Controller USB ids, when the engine reported them.</summary>
    public string? ControllerVid { get; set; }
    public string? ControllerPid { get; set; }
    public List<string> Effects { get; set; } = new();
    public string? MotherboardModel { get; set; }
    public string? MotherboardManufacturer { get; set; }
    /// <summary>Full board name (manufacturer + model) as reported.</summary>
    public string? MotherboardName { get; set; }
    public int OnboardLeds { get; set; }
    public int Rgb12vHeaders { get; set; }
    public bool SafeMode { get; set; }
    public string? SafeModeWarning { get; set; }
    public string? StatusMessage { get; set; }
    public string? Error { get; set; }
    /// <summary>Distinct failure kind (timeout/crash/device/...).</summary>
    public EngineErrorKind ErrorKind { get; set; } = EngineErrorKind.None;
}

/// <summary>
/// A saved profile exactly as the engine returned it (profile-apply
/// / profile-load "profile" object). Fields the engine did not
/// report stay null/empty; nothing is invented. Colors is the raw
/// reported list: a legacy gradient profile may still carry it, in
/// which case it is ignored and the look falls back to Static
/// (gradient feature removed in v1.9).
/// </summary>
public sealed class SavedProfileInfo
{
    public string Name { get; set; } = "";
    public List<string> Channels { get; set; } = new();
    public string? Effect { get; set; }
    public string? Color { get; set; }
    public List<string> Colors { get; set; } = new();
    public int? Brightness { get; set; }
    public int? Speed { get; set; }
    public int? HueShift { get; set; }
    public int? ColourSaturation { get; set; }
    public int? ColourLightness { get; set; }
    public int? Gamma { get; set; }
    public int? RedGain { get; set; }
    public int? GreenGain { get; set; }
    public int? BlueGain { get; set; }
}

public sealed class ApplyResult
{
    public bool Ok { get; set; }
    public List<string> AppliedChannels { get; set; } = new();
    public List<string> SkippedChannels { get; set; } = new();
    public string? Error { get; set; }
    public bool SafeMode { get; set; }
    public bool Halted { get; set; }
    public bool BackendUnavailable { get; set; }
    /// <summary>Distinct failure kind; Partial is never success.</summary>
    public EngineErrorKind ErrorKind { get; set; } = EngineErrorKind.None;
    /// <summary>The profile the engine returned with a profile-apply
    /// confirmation, when it returned one; otherwise null.</summary>
    public SavedProfileInfo? Profile { get; set; }
}

public sealed record AppliedSnapshot(
    EffectId Effect, string Color, int Brightness, int Speed, bool Enabled,
    List<string> Channels);

public sealed record BannerMessage(string Title, string? Detail, bool Retry);

public sealed class AppState
{
    public NavId CurrentPage { get; set; } = NavId.Home;

    /// <summary>
    /// The single authoritative lighting-power state machine
    /// (Models/LightingPower.cs). Every page and service reads
    /// this; nobody keeps a private on/off flag. It starts
    /// Unknown: no command has been confirmed yet, so claiming
    /// on or off would be invented.
    /// </summary>
    public LightingPowerMachine Power { get; } = new();

    /// <summary>Read-only display mirror of the power machine
    /// (true only while confirmed on, or turning off / in error
    /// with last-confirmed on). Writing a draft, a profile or a
    /// saved look never sets this; only an engine-confirmed
    /// power transition moves it.</summary>
    public bool LightingEnabled => Power.DisplayOn;
    public EffectId Effect { get; set; } = EffectId.RainbowWave;
    public string Color { get; set; } = "#A020F0";
    public int Brightness { get; set; } = 100;
    public int Speed { get; set; } = 50;
    // Advanced Colour Engine. Saturation/lightness neutral at 50.
    // Hue feature removed (v1.7, owner's order): HueShift is kept
    // only so old saved files/profiles still parse; it is always
    // reset to 0 on load and never applied to any colour.
    public int HueShift { get; set; } = 0;
    /// <summary>Exact colour mode (v1.7, default ON every start):
    /// the picked colour / preset is previewed and sent exactly as
    /// chosen. Saved saturation/lightness/gamma/gain values do not
    /// touch it. Moving an Advanced slider (or a
    /// saturation/temperature preset) is the only opt-in that
    /// turns this off, visibly, for this session; picking a colour
    /// or preset turns it back on. The slider values themselves
    /// are never silently changed.</summary>
    public bool ExactColourMode { get; set; } = true;
    public int ColourSaturation { get; set; } = 50;
    public int ColourLightness { get; set; } = 50;
    public int Gamma { get; set; } = 100;
    public int RedGain { get; set; } = 100;
    public int GreenGain { get; set; } = 100;
    public int BlueGain { get; set; } = 100;
    public EffectDirection Direction { get; set; } = EffectDirection.Forward;
    public Dictionary<string, ZoneLightingConfig> ZoneConfigs { get; } =
        new(StringComparer.OrdinalIgnoreCase);
    public IReadOnlyList<DeviceCapabilityRecord> IntelligenceRecords =>
        Services.DeviceIntelligenceService.Discover(Detect);

    public DetectResult? Detect { get; set; }

    /// <summary>
    /// Single source of truth distinguishing preview (the draft
    /// fields above), saved, requested and engine-confirmed
    /// hardware state. <see cref="Snapshot"/> and
    /// <see cref="Applied"/> are read mirrors of the confirmed
    /// state only; a request is never shown as success.
    /// </summary>
    public LightingTruth Truth { get; } = new();
    public List<string> Selected { get; set; } = new();
    /// <summary>Selected channels the last detect no longer
    /// authorises. The selection itself is preserved across
    /// Retry Detection / reconnect; these are unavailable,
    /// never written, and recover by themselves when a later
    /// detect authorises them again.</summary>
    public List<string> UnavailableSelected { get; set; } = new();
    /// <summary>True once a detect that answered with a
    /// controller has initialised the selection. Distinguishes
    /// "never chosen" (first boot selects authorised channels)
    /// from a deliberate empty selection, which Retry Detection
    /// must preserve.</summary>
    public bool SelectionInitialised { get; set; }
    public List<string> Applied { get; set; } = new();
    public AppliedSnapshot? Snapshot { get; set; }
    /// <summary>Full draft signature (ApplyButtonLogic) of the
    /// look the engine last confirmed, captured at request time
    /// so an edit made while an apply was in flight can never
    /// be marked applied. Null when no confirmed look is known
    /// to match the draft fields.</summary>
    public string? ConfirmedDraftSignature { get; set; }
    /// <summary>True only when the last apply fully succeeded
    /// (every requested channel confirmed). A failed or
    /// partial apply clears it, so the Apply button reads
    /// "Apply to device" again for a retry instead of
    /// "Applied".</summary>
    public bool ConfirmedApplyComplete { get; set; }
    public bool Applying { get; set; }
    /// <summary>True while a power command awaits the engine
    /// answer (TurningOn/TurningOff). Derived from the machine
    /// so it can never disagree with the displayed state.</summary>
    public bool PowerBusy => Power.IsPending;
    public string? LastApplyMessage { get; set; }
    /// <summary>
    /// Outcome type of the last apply attempt, so the Studio message
    /// dot follows the result itself, never a substring of its text.
    /// Null until an apply has actually been attempted.
    /// </summary>
    public bool? LastApplyOk { get; set; }
    public BannerMessage? Banner { get; set; }

    public const string Licence = "GPL-3.0";
    public const string Author = "Dawood Musa";

    public bool BackendUnavailable => Detect?.BackendUnavailable == true;
    public bool SafeMode => Detect?.SafeMode == true;
    public bool ControllerPresent => Detect?.ControllerPresent == true;

    public bool PreviewSynced =>
        !Truth.ConfirmedStale &&
        UnavailableSelected.Count == 0 &&
        Selected.Count > 0 &&
        Selected.All(c => Applied.Contains(c)) &&
        Snapshot is not null &&
        Snapshot.Effect == Effect &&
        Snapshot.Color == Color &&
        Snapshot.Brightness == Brightness &&
        Snapshot.Speed == Speed &&
        Snapshot.Enabled == LightingEnabled;

    /// <summary>Exact design swatches.</summary>
    public static string[] Swatches => new[]
    {
        "#FF0000", "#FFA500", "#FFEA00", "#00E65C",
        "#00E5FF", "#0057FF", "#A020F0", "#FF4FA3"
    };

    /// <summary>Swatch names, parallel to <see cref="Swatches"/>.</summary>
    public static string[] SwatchNames => new[]
    {
        "Red", "Orange", "Yellow", "Green",
        "Cyan", "Blue", "Purple", "Pink"
    };

    /// <summary>Effects whose output actually uses the picked colour.
    /// Derived from the single authoritative registry.</summary>
    public static bool EffectUsesColour(EffectId id) =>
        EffectRegistry.Definition(id).ColourSource == EffectColourSource.PickedColour;

    /// <summary>
    /// Which Studio controls a state honestly offers. Rainbow /
    /// Spectrum generate their own colours (no swatches); Static
    /// has no speed.
    /// </summary>
    public bool ShowSwatches => EffectUsesColour(Effect);
    public bool ShowSpeed =>
        EffectRegistry.Definition(Effect).UsesSpeed;
    public bool GeneratesOwnColours =>
        EffectRegistry.Definition(Effect).ColourSource == EffectColourSource.Generated;

    /// <summary>Preview caption label: the draft effect being shown.</summary>
    public string PreviewLabel => EffectLabel(Effect);

    public static string EffectLabel(EffectId id) =>
        EffectRegistry.Definition(id).Label;

    /// <summary>
    /// Backend effect name, exactly as the engine reported it. A
    /// design effect the engine does not offer returns null and is
    /// never sent under a guessed or substituted name; it stays
    /// preview-only (see <see cref="Capability"/>).
    /// </summary>
    public string? BackendEffectName(EffectId id) =>
        EffectRegistry.ResolveBackendName(id,
            BackendUnavailable ? null : Detect?.Effects);

    /// <summary>UI-facing capability of one effect, from the backend report.</summary>
    public EffectCapability Capability(EffectId id) =>
        CapabilityModel.Effect(Detect, id);

    /// <summary>Capabilities for every registry effect, in registry order.</summary>
    public IReadOnlyList<EffectCapability> EffectCapabilities =>
        CapabilityModel.Effects(Detect);

    /// <summary>Capability of the current draft effect.</summary>
    public EffectCapability CurrentCapability => Capability(Effect);

    /// <summary>Channels the UI may enable right now.</summary>
    public IReadOnlyList<string> EnabledChannels =>
        CapabilityModel.EnabledChannels(Detect);

}
