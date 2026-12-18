using System;
using System.Collections.Generic;
using System.Linq;

namespace NrgbWinUI.Models;

/// <summary>What an Apply button shows right now (Dawood,
/// 2026-12-17): "Applied" (disabled, grey) only while the exact
/// current selection is the one the engine last confirmed in
/// full; any change to colour, effect, brightness, speed or any
/// other draft field flips it back to an enabled
/// "Apply to device". A failed or partial apply never shows
/// "Applied".</summary>
public readonly record struct ApplyButtonPresentation(
    string Label, bool IsEnabled, bool IsApplied);

public static class ApplyButtonLogic
{
    public const string AppliedLabel = "Applied";
    public const string ApplyLabel = "Apply to device";

    /// <summary>Every draft field that is part of the look sent
    /// on Apply, colour-engine values, direction and per-zone
    /// overrides included. Lighting power is deliberately not
    /// part of the signature: AlreadyApplied checks it
    /// separately, so a power-on restore of the same look can
    /// still read "Applied".</summary>
    public static string DraftSignature(AppState s) =>
        string.Join("|",
            s.Effect, s.Color.ToUpperInvariant(), s.Brightness,
            s.Speed, s.Direction, s.ExactColourMode,
            s.ColourSaturation, s.ColourLightness, s.Gamma,
            s.RedGain, s.GreenGain, s.BlueGain,
            ZoneSignature(s));

    private static string ZoneSignature(AppState s) =>
        string.Join(";", s.ZoneConfigs
            .OrderBy(kv => kv.Key, StringComparer.OrdinalIgnoreCase)
            .Select(kv => string.Join(":",
                kv.Key, kv.Value.FollowsMaster, kv.Value.Effect,
                kv.Value.Color.ToUpperInvariant(),
                kv.Value.Brightness, kv.Value.Speed,
                kv.Value.Direction)));

    public static bool DraftMatchesConfirmed(
        string? confirmedSignature, string draftSignature) =>
        confirmedSignature is not null &&
        confirmedSignature == draftSignature;

    /// <summary>True only when the draft is exactly the look
    /// the engine confirmed, lighting is confirmed on, the last
    /// apply fully succeeded, and the selected zones are exactly
    /// the confirmed zones (no more, no fewer). Selecting or
    /// deselecting any zone therefore re-enables Apply.</summary>
    public static bool IsAlreadyApplied(
        string? confirmedSignature, string draftSignature,
        bool lightingOnAndComplete,
        IReadOnlyCollection<string> selected,
        IReadOnlyCollection<string> applied) =>
        lightingOnAndComplete &&
        DraftMatchesConfirmed(confirmedSignature, draftSignature) &&
        selected.Count > 0 &&
        selected.Count == applied.Count &&
        selected.All(applied.Contains);

    public static ApplyButtonPresentation Present(
        bool applying, string? blockedReason, bool alreadyApplied)
    {
        if (applying)
            return new ApplyButtonPresentation(
                "Applying\u2026", false, false);
        if (alreadyApplied)
            return new ApplyButtonPresentation(
                AppliedLabel, false, true);
        if (blockedReason is not null)
            return new ApplyButtonPresentation(
                blockedReason, false, false);
        return new ApplyButtonPresentation(ApplyLabel, true, false);
    }
}
