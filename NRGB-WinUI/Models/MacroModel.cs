namespace NrgbWinUI.Models;

// Macro model (Stage 1 expanded, clean-room, our own design).
//
// Static analysis showed the shape of a macro system - input
// triggers paired with actions - but no runtime conditions,
// scheduler or side effects were observed. So this is our own
// lighting-only design: a trigger kind, an ordered list of
// lighting actions, validation, and a dry-run plan. Building a
// plan executes nothing. OS-level actions (running programs,
// injecting keys, killing processes, pasting text) are refused
// by design: N/RGB macros change lighting, nothing else.
// Trigger runtime (watching apps/audio/keys) is NOT VERIFIED and
// not implemented here; only manual/profile triggers can be
// planned today.

public enum MacroTriggerKind
{
    Manual,
    ProfileApplied,
    EffectApplied,
    LayoutApplied,
    ApplicationStarted,
    ApplicationEnded,
    AudioPlaying,
    KeyPressed,
    SystemIdle,
    SystemLock,
    SystemResume
}

public enum MacroActionKind
{
    ActivateEffect,
    NextEffect,
    PreviousEffect,
    SetBrightness,
    ActivateLayout,
    EnableDevice,
    DisableDevice,
    PauseCanvas,
    ResumeCanvas,
    Wait
}

public sealed record MacroAction(
    MacroActionKind Kind,
    string? Value = null,
    int? Number = null);

public sealed record MacroDefinition(
    string Id,
    string Name,
    MacroTriggerKind Trigger,
    string? TriggerValue,
    IReadOnlyList<MacroAction> Actions,
    bool Enabled = true)
{
    /// <summary>Triggers whose runtime watching is not implemented:
    /// a macro using one can be stored and planned, but must be
    /// labelled NOT VERIFIED until a watcher exists and is tested.</summary>
    public bool TriggerRuntimeVerified =>
        Trigger is MacroTriggerKind.Manual
            or MacroTriggerKind.ProfileApplied
            or MacroTriggerKind.EffectApplied
            or MacroTriggerKind.LayoutApplied;

    public string? ValidationError()
    {
        if (string.IsNullOrWhiteSpace(Id) ||
            string.IsNullOrWhiteSpace(Name))
            return "Macro needs an id and a name.";
        if (Actions.Count == 0)
            return "Macro needs at least one action.";
        if (Actions.Count > 32)
            return "Macro has too many actions (maximum 32).";
        foreach (var action in Actions)
        {
            var error = action.Kind switch
            {
                MacroActionKind.ActivateEffect =>
                    LocalEffectRegistry.Find(action.Value) is null &&
                    EffectRegistry.Capabilities(null)
                        .All(e => !string.Equals(
                            e.Definition.Label, action.Value,
                            StringComparison.OrdinalIgnoreCase))
                        ? $"Unknown effect '{action.Value}'."
                        : null,
                MacroActionKind.SetBrightness =>
                    action.Number is < 0 or > 100 or null
                        ? "Brightness action needs 0-100."
                        : null,
                MacroActionKind.Wait =>
                    action.Number is < 0 or > 60000 or null
                        ? "Wait action needs 0-60000 ms."
                        : null,
                MacroActionKind.ActivateLayout or
                MacroActionKind.EnableDevice or
                MacroActionKind.DisableDevice =>
                    string.IsNullOrWhiteSpace(action.Value)
                        ? $"{action.Kind} needs a target name."
                        : null,
                _ => null
            };
            if (error is not null) return error;
        }
        return null;
    }
}

/// <summary>One planned step. A plan is a description of intent;
/// executing it still goes through the gated Apply path, and a
/// device step for a non-VERIFIED device is planned as refused.</summary>
public sealed record MacroPlanStep(
    int Index,
    MacroActionKind Kind,
    string Description,
    bool Refused,
    string? RefusalReason);

public static class MacroPlanner
{
    public static IReadOnlyList<MacroPlanStep> Plan(
        MacroDefinition macro,
        IReadOnlyList<IDevicePlugin>? plugins = null)
    {
        if (macro.ValidationError() is { } error)
            return new[]
            {
                new MacroPlanStep(0, MacroActionKind.Wait,
                    "Macro is not valid", true, error)
            };
        var steps = new List<MacroPlanStep>();
        for (var i = 0; i < macro.Actions.Count; i++)
        {
            var action = macro.Actions[i];
            var refused = false;
            string? reason = null;
            if (action.Kind is MacroActionKind.EnableDevice
                    or MacroActionKind.DisableDevice &&
                plugins is not null)
            {
                var plugin = plugins.FirstOrDefault(p =>
                    string.Equals(p.Identity.DisplayName, action.Value,
                        StringComparison.OrdinalIgnoreCase) ||
                    string.Equals(p.Identity.PluginId, action.Value,
                        StringComparison.OrdinalIgnoreCase));
                if (plugin is null)
                {
                    refused = true;
                    reason = "Device is not connected.";
                }
                else if (!plugin.Identity.MayRender)
                {
                    refused = true;
                    reason = $"{plugin.Identity.DisplayName} is " +
                             $"{plugin.Identity.StatusLabel}; " +
                             "no commands are sent.";
                }
            }
            steps.Add(new MacroPlanStep(
                i, action.Kind,
                Describe(action), refused, reason));
        }
        return steps;
    }

    private static string Describe(MacroAction action) =>
        action.Kind switch
        {
            MacroActionKind.ActivateEffect =>
                $"Activate effect '{action.Value}'",
            MacroActionKind.NextEffect => "Next effect",
            MacroActionKind.PreviousEffect => "Previous effect",
            MacroActionKind.SetBrightness =>
                $"Set brightness to {action.Number}%",
            MacroActionKind.ActivateLayout =>
                $"Activate layout '{action.Value}'",
            MacroActionKind.EnableDevice =>
                $"Enable device '{action.Value}'",
            MacroActionKind.DisableDevice =>
                $"Disable device '{action.Value}'",
            MacroActionKind.PauseCanvas => "Pause canvas",
            MacroActionKind.ResumeCanvas => "Resume canvas",
            MacroActionKind.Wait => $"Wait {action.Number} ms",
            _ => action.Kind.ToString()
        };
}
