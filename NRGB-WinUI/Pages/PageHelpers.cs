using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Shapes;
using Windows.System;
using NrgbWinUI.Controls;
using NrgbWinUI.Models;
using NrgbWinUI.Services;
using Windows.UI;

namespace NrgbWinUI.Pages;

/// <summary>Shared building blocks so every page looks the same.</summary>
public static class PageHelpers
{
    internal static Color ApplyEngine(Color c, AppState s)
    {
        var r = ColourEngine.Apply(new RgbColour(c.R, c.G, c.B), s);
        return Color.FromArgb(255,
            (byte)Math.Clamp(Math.Round(r.R), 0, 255),
            (byte)Math.Clamp(Math.Round(r.G), 0, 255),
            (byte)Math.Clamp(Math.Round(r.B), 0, 255));
    }

    internal static Color ToColor(RgbColour c) => Color.FromArgb(255,
        (byte)Math.Clamp(Math.Round(c.R), 0, 255),
        (byte)Math.Clamp(Math.Round(c.G), 0, 255),
        (byte)Math.Clamp(Math.Round(c.B), 0, 255));

    internal static Color Hsl(double h, double s, double l)
    {
        h = ((h % 360) + 360) % 360;
        var c = (1 - Math.Abs(2 * l - 1)) * s;
        var x = c * (1 - Math.Abs(h / 60 % 2 - 1));
        var mm = l - c / 2;
        double r = 0, g = 0, b = 0;
        if (h < 60) { r = c; g = x; }
        else if (h < 120) { r = x; g = c; }
        else if (h < 180) { g = c; b = x; }
        else if (h < 240) { g = x; b = c; }
        else if (h < 300) { r = x; b = c; }
        else { r = c; b = x; }
        return Color.FromArgb(255,
            (byte)Math.Round((r + mm) * 255),
            (byte)Math.Round((g + mm) * 255),
            (byte)Math.Round((b + mm) * 255));
    }

    public static Color ParseHex(string hex)
    {
        if (hex is not { Length: >= 7 } || hex[0] != '#')
            return Color.FromArgb(0, 0, 0, 0);
        try
        {
            return Color.FromArgb(255,
                Convert.ToByte(hex.Substring(1, 2), 16),
                Convert.ToByte(hex.Substring(3, 2), 16),
                Convert.ToByte(hex.Substring(5, 2), 16));
        }
        catch (FormatException) { return Color.FromArgb(0, 0, 0, 0); }
        catch (OverflowException) { return Color.FromArgb(0, 0, 0, 0); }
    }

    internal static Color BlendHslShorterHue(Color a, Color b, double frac)
    {
        var c = ColourEngine.BlendHslShorterHue(
            new RgbColour(a.R, a.G, a.B),
            new RgbColour(b.R, b.G, b.B), frac);
        return Color.FromArgb(255,
            (byte)Math.Clamp(Math.Round(c.R), 0, 255),
            (byte)Math.Clamp(Math.Round(c.G), 0, 255),
            (byte)Math.Clamp(Math.Round(c.B), 0, 255));
    }

    public static Brush Res(string key) =>
        (Brush)Application.Current.Resources[key];

    // ---------- confirmed-draft truth (stale-Synced guard) ----------
    // The confirmed draft signature lives on App.State and is
    // captured by AppController / the profile route at request
    // time, from the exact look that was sent. It is never
    // captured from whatever draft happens to be on screen when
    // a page first notices a new snapshot: an edit made while an
    // apply was in flight (or right after it) therefore un-syncs
    // the labels and flips Apply back to "Apply to device"
    // instead of being marked applied. App.State.Applied itself
    // is kept as the record of channels still lit with the
    // confirmed look, so deselect-restore and power-off still
    // cover them.

    /// <summary>Every draft field that is sent on Apply,
    /// colour-engine values, direction and zone overrides
    /// included (Models/ApplyButtonLogic).</summary>
    public static string DraftSignature() =>
        ApplyButtonLogic.DraftSignature(App.State);

    /// <summary>Kept for every draft-edit handler. No recording
    /// is needed any more: the confirmed signature was captured
    /// at request time, so any later edit mismatches it by
    /// construction and re-enables Apply.</summary>
    public static void NoteDraftEdited()
    {
    }

    private static bool BasicMatches(AppliedSnapshot snap)
    {
        var s = App.State;
        return snap.Effect == s.Effect && snap.Color == s.Color &&
               snap.Brightness == s.Brightness && snap.Speed == s.Speed &&
               snap.Enabled == s.LightingEnabled;
    }

    /// <summary>True only when the current draft, colour-engine
    /// values included, is exactly the draft the engine last
    /// confirmed and that confirmation is still current.</summary>
    public static bool DraftMatchesConfirmed()
    {
        var s = App.State;
        return !s.Truth.ConfirmedStale &&
               s.Snapshot is not null && BasicMatches(s.Snapshot) &&
               ApplyButtonLogic.DraftMatchesConfirmed(
                   s.ConfirmedDraftSignature, DraftSignature());
    }

    public static bool IsChannelSynced(string channel) =>
        DraftMatchesConfirmed() &&
        App.State.Applied.Contains(channel) &&
        App.State.Selected.Contains(channel);

    public static int SyncedCount(IEnumerable<string> channels) =>
        DraftMatchesConfirmed()
            ? channels.Count(c => App.State.Applied.Contains(c))
            : 0;

    public static bool IsPreviewSynced()
    {
        var s = App.State;
        return s.Selected.Count > 0 &&
               s.Selected.All(c => s.Applied.Contains(c)) &&
               DraftMatchesConfirmed();
    }

    /// <summary>True when the current selection is exactly what
    /// the engine last confirmed in full and lighting is on:
    /// the Apply button reads "Applied" and stays disabled.
    /// Changing colour, swatch, HEX, custom picker, effect,
    /// brightness, speed, history, favourite, profile or the
    /// selected zones makes this false and the button reads an
    /// enabled "Apply to device" again. A failed or partial
    /// apply also makes this false, so Apply can be retried.
    /// Before the first confirmed apply there is no confirmed
    /// signature, so this is false and Apply stays available.</summary>
    public static bool AlreadyApplied()
    {
        var s = App.State;
        return s.Snapshot is not null && BasicMatches(s.Snapshot) &&
               ApplyButtonLogic.IsAlreadyApplied(
                   s.ConfirmedDraftSignature, DraftSignature(),
                   s.LightingEnabled && s.ConfirmedApplyComplete &&
                       !s.Truth.ConfirmedStale,
                   s.Selected, s.Applied);
    }

    /// <summary>The one Apply-button presentation for Home and
    /// Lighting Studio: "Applying\u2026", the blocking reason,
    /// "Applied" (disabled) or "Apply to device" (enabled).</summary>
    public static ApplyButtonPresentation ApplyPresentation(
        string? blockedReason) =>
        ApplyButtonLogic.Present(
            App.State.Applying, blockedReason, AlreadyApplied());

    /// <summary>Grey background for an Apply button whose draft
    /// is already applied; the violet gradient returns as soon
    /// as a new colour/draft is selected.</summary>
    public static Brush ApplyButtonBackground(bool alreadyApplied) =>
        alreadyApplied
            ? new SolidColorBrush(
                Microsoft.UI.ColorHelper.FromArgb(255, 58, 63, 82))
            : Res("VioletGradient");

    /// <summary>One white selection ring living in an overlay
    /// canvas above the swatch row. When the selected colour
    /// changes the ring slides (280ms ease-out) from the old
    /// swatch to the new one instead of jumping; the first
    /// placement snaps. A null target (custom colour) fades the
    /// ring out where it stands.</summary>
    public static void MoveSelectionRing(Canvas canvas,
        FrameworkElement? target, double ringSize = 40, bool animate = true)
    {
        var ring = canvas.Children.OfType<Ellipse>()
            .FirstOrDefault(e => Equals(e.Tag, "selection-ring"));
        if (ring is null)
        {
            ring = new Ellipse
            {
                Width = ringSize,
                Height = ringSize,
                Fill = new SolidColorBrush(
                    Microsoft.UI.Colors.Transparent),
                Stroke = Res("TextBrush"),
                StrokeThickness = 2,
                IsHitTestVisible = false,
                Opacity = 0,
                Tag = "selection-ring"
            };
            canvas.Children.Add(ring);
        }
        if (target is null)
        {
            Animate(ring, "Opacity", 0, 180);
            return;
        }
        ring.Width = ringSize;
        ring.Height = ringSize;
        // Only the newest placement may move the ring. A queued
        // placement for a cell from an older rebuild must not land
        // after the current selection and leave the circle behind.
        var generation = canvas.Tag is int current ? current + 1 : 1;
        canvas.Tag = generation;
        target.DispatcherQueue.TryEnqueue(() =>
        {
            bool Place()
            {
                if (canvas.Tag is not int latest ||
                    latest != generation)
                    return true;
                try
                {
                    // A freshly rebuilt cell can reach this queue
                    // before layout, when ActualWidth/Height are
                    // still 0. Placing then would shift the ring
                    // half a cell left/up (clipped on the first
                    // swatch), so wait for real layout instead.
                    if (!target.IsLoaded ||
                        target.ActualWidth <= 0 ||
                        target.ActualHeight <= 0)
                        return false;
                    var point = target.TransformToVisual(canvas)
                        .TransformPoint(
                            new Windows.Foundation.Point(0, 0));
                    // TransformToVisual includes the hover scale.
                    // Recover the cell centre first so the ring is
                    // centred on the disc, not shifted by scaling.
                    var scaleX = 1.0;
                    var scaleY = 1.0;
                    if (target.RenderTransform is ScaleTransform scale)
                    {
                        scaleX = scale.ScaleX;
                        scaleY = scale.ScaleY;
                    }
                    var x = point.X +
                        target.ActualWidth * scaleX / 2 - ringSize / 2;
                    var y = point.Y +
                        target.ActualHeight * scaleY / 2 - ringSize / 2;
                    if (!animate || double.IsNaN(Canvas.GetLeft(ring)) || double.IsNaN(Canvas.GetTop(ring)))
                    {
                        // Page open/rebuild: ring starts ON selected colour, no travel.
                        Canvas.SetLeft(ring, x); Canvas.SetTop(ring, y);
                        Animate(ring, "(Canvas.Left)", x, 1);
                        Animate(ring, "(Canvas.Top)", y, 1);
                        ring.Opacity = 1; Animate(ring, "Opacity", 1, 1);
                    }
                    else
                    {
                        Animate(ring, "(Canvas.Left)", x, 280);
                        Animate(ring, "(Canvas.Top)", y, 280);
                        Animate(ring, "Opacity", 1, 180);
                    }
                    return true;
                }
                catch
                {
                    // Stale cell from a rebuild that already
                    // replaced it; the newest build moves the
                    // ring itself.
                    return true;
                }
            }
            if (!Place())
            {
                EventHandler<object>? handler = null;
                handler = (_, _) =>
                {
                    if (Place() && handler is not null)
                        target.LayoutUpdated -= handler;
                };
                target.LayoutUpdated += handler;
            }
        });
    }

    /// <summary>Move the existing selection ring to the cell whose
    /// Tag is the current effective colour (swatch tags are exact
    /// design colours; the stored draft colour is the inverse
    /// base), without rebuilding the swatch row. Rebuilding on
    /// every colour click destroyed the pressed cell and let
    /// stale ring placements win.</summary>
    public static void SyncSelectionRing(Panel panel, Canvas canvas)
    {
        var effective = ColourEngine.ApplyHex(
            App.State.Color, App.State);
        var target = panel.Children.OfType<FrameworkElement>()
            .FirstOrDefault(cell => cell.Tag is string hex &&
                string.Equals(hex, effective,
                    StringComparison.OrdinalIgnoreCase));
        MoveSelectionRing(canvas, target, animate: false);
    }

    // ---------- power / apply gating (single wording) ----------
    // Every Apply surface (Home, Studio, Sync master, profile
    // rows, driver apply) asks here, so the reason a button is
    // disabled is identical everywhere and always matches the
    // AppController gate that would refuse the write.

    /// <summary>Selected zones that are actually controllable
    /// right now. Detection-only selections never count.</summary>
    public static int ControllableSelectedCount()
    {
        var s = App.State;
        return s.Selected.Count(s.EnabledChannels.Contains);
    }

    /// <summary>Why Apply is disabled, or null when it may run.
    /// ConfirmedOff uses the exact required wording.</summary>
    public static string? ApplyDisabledReason()
    {
        var s = App.State;
        if (s.Applying) return "Applying\u2026";
        return s.Power.State switch
        {
            LightingPowerState.ConfirmedOff => ControllableSelectedCount() == 0
                ? "Select a device first"
                : "Turn lighting on first",
            LightingPowerState.TurningOn =>
                "Turning lighting on\u2026",
            LightingPowerState.TurningOff =>
                "Turning lighting off\u2026",
            LightingPowerState.Error =>
                "Retry the power change first",
            LightingPowerState.Unavailable =>
                "Lighting unavailable",
            LightingPowerState.Unknown or _ => ControllableSelectedCount() == 0
                ? s.Selected.Count == 0
                    ? "Select a device first"
                    : "No controllable device selected"
                : s.Power.CanApply ? null : "Turn lighting on first"
        };
    }

    /// <summary>Preview caption state: the preview is always a
    /// draft; this word says what the hardware is confirmed to
    /// be doing, so draft, confirmed and verified never blur.</summary>
    public static string HardwareCaptionState(bool synced)
    {
        var s = App.State;
        return s.Power.State switch
        {
            LightingPowerState.ConfirmedOff =>
                "Draft preview \u00b7 hardware off",
            LightingPowerState.TurningOn =>
                "Draft preview \u00b7 turning on\u2026",
            LightingPowerState.TurningOff =>
                "Draft preview \u00b7 turning off\u2026",
            LightingPowerState.Error =>
                "Draft preview \u00b7 power error",
            LightingPowerState.Unavailable =>
                "Draft preview \u00b7 unavailable",
            LightingPowerState.Unknown => s.Selected.Count > 0
                ? $"Draft preview \u00b7 {s.Selected.Count} selected"
                : "Draft preview \u00b7 no device selected",
            _ => synced
                ? "Confirmed on hardware"
                : s.Selected.Count > 0
                    ? $"Draft preview \u00b7 {s.Selected.Count} selected"
                    : "Draft preview \u00b7 no device selected"
        };
    }

    // ---------- queued selection / apply (never a silent no-op) ----------
    // AppController.ApplyAsync returns silently while an apply is
    // in flight, so a select during an apply used to leave the
    // switch ON with the zone never lit and no message. Every
    // page select/deselect/apply now goes through this gate: it
    // waits for the in-flight work, says so in the banner, and
    // only then runs. A 30s cap (engine timeout is 20s) ends in
    // an honest busy message with the selection unchanged.

    private static readonly SemaphoreSlim SelectionGate = new(1, 1);

    private static async Task<bool> WaitForIdleAsync()
    {
        for (var i = 0; i < 300; i++)
        {
            if (!App.State.Applying && !App.State.PowerBusy) return true;
            await Task.Delay(100);
        }
        return !App.State.Applying && !App.State.PowerBusy;
    }

    private static async Task RunQueuedAsync(string what, Func<Task> run)
    {
        await SelectionGate.WaitAsync();
        try
        {
            if (App.State.Applying || App.State.PowerBusy)
            {
                App.State.Banner = new BannerMessage(
                    "Apply in progress",
                    $"{what} is queued and will run when the current " +
                    "apply finishes. Nothing has been sent yet.",
                    Retry: false);
                AppController.Notify();
                if (!await WaitForIdleAsync())
                {
                    App.State.Banner = new BannerMessage(
                        "Still busy",
                        $"{what} was not run: the previous apply did " +
                        "not finish. Your selection was left unchanged.",
                        Retry: false);
                    App.State.LastApplyOk = false;
                    AppController.Notify();
                    return;
                }
            }
            await run();
        }
        finally
        {
            SelectionGate.Release();
        }
    }

    public static Task QueueSelectAsync(string[] channels) =>
        RunQueuedAsync("Selection",
            () => AppController.SelectChannelsAsync(channels));

    public static Task QueueDeselectAsync(string[] channels) =>
        RunQueuedAsync("Deselection",
            () => AppController.DeselectChannelsAsync(channels));

    public static Task QueueApplyAsync(string[]? channels = null) =>
        RunQueuedAsync("Apply", () => AppController.ApplyAsync(
            OwnerOperationContext.Explicit("apply-button"), channels));

    // ---------- re-detect that preserves confirmed state ----------
    // BootAsync (Services) resets selection to all controllable
    // and clears Applied/Snapshot/Truth. Retry / Check again /
    // Settings diagnostics must not destroy that bookkeeping while
    // the hardware may still be lit, so the confirmed state is
    // captured first and restored, filtered to channels the fresh
    // detect still authorises, through Truth confirm + Snapshot.
    // Safe mode / backend down / no controller: the fresh banner
    // stands and no Synced claim is restored.

    public static async Task RedetectPreservingAsync()
    {
        var s = App.State;
        var priorSelected = s.Selected.ToList();
        var priorApplied = s.Applied.ToList();
        var priorSnapshot = s.Snapshot;
        var priorSignature = s.ConfirmedDraftSignature;
        var priorComplete = s.ConfirmedApplyComplete;
        var priorMessage = s.LastApplyMessage;
        var priorOk = s.LastApplyOk;
        // Only a usable prior detect has selection/confirmed
        // state worth preserving; after a failed boot the fresh
        // detect's select-all-controllable stands (splash retry).
        var hadDetect = s.Detect is { BackendUnavailable: false,
            SafeMode: false, ControllerPresent: true };

        await AppController.BootAsync();

        var detect = s.Detect;
        if (!hadDetect || detect is null || detect.BackendUnavailable ||
            detect.SafeMode || !detect.ControllerPresent)
        {
            s.ConfirmedDraftSignature = null;
            s.ConfirmedApplyComplete = false;
            AppController.Notify();
            return;
        }

        var controllable = detect.ControllableChannels.Distinct().ToList();
        s.Selected = priorSelected.Where(controllable.Contains)
            .Distinct().ToList();
        var applied = priorApplied.Where(controllable.Contains)
            .Distinct().ToList();
        if (priorSnapshot is not null && applied.Count > 0)
        {
            var request = s.Truth.BeginRequest(
                priorSnapshot.Effect, priorSnapshot.Color,
                priorSnapshot.Brightness, priorSnapshot.Speed,
                priorSnapshot.Enabled, applied);
            if (s.Truth.Confirm(request, applied))
            {
                s.Snapshot = s.Truth.Confirmed;
                s.Applied = applied;
                s.ConfirmedDraftSignature = priorSignature;
                s.ConfirmedApplyComplete = priorComplete;
                // Power returns to ConfirmedOn only because a
                // confirmed snapshot was restored onto channels
                // the fresh detect still authorises. Without a
                // snapshot the BootAsync Unknown/Unavailable
                // stands: a detect does not report power state.
                s.Power.ConfirmOn(
                    s.Power.LastConfirmedLook ??
                    PowerLook.FromDraft(s, applied), applied);
            }
            else
            {
                s.Snapshot = null;
                s.Applied = new List<string>();
                s.ConfirmedDraftSignature = null;
            s.ConfirmedApplyComplete = false;
            }
        }
        else
        {
            s.Snapshot = null;
            s.Applied = new List<string>();
            s.ConfirmedDraftSignature = null;
            s.ConfirmedApplyComplete = false;
        }
        s.LastApplyMessage = priorMessage;
        s.LastApplyOk = priorOk;
        AppController.Notify();
    }

    // ---------- profile apply through Truth + Snapshot ----------
    // One route for Settings and Sync Center. Only engine-confirmed
    // channels count; a partial confirmation keeps exactly that
    // subset. The screen is restored engine-first: from the profile
    // the engine returned with its confirmation, validated whole
    // (stops 2-8, mode from the returned effect). The local look
    // mirror is only a fallback for when the engine returned no
    // profile, and it is validated the same way. With neither, the
    // draft fields are unknown, so no snapshot/signature is
    // fabricated: channels are recorded as applied (restore/
    // power-off still cover them) but nothing is labelled Synced
    // and the message says the preview may not match.

    public sealed record ProfileApplyOutcome(
        bool Confirmed, bool Partial, string Message);

    public static async Task<ProfileApplyOutcome> ApplyProfileAsync(
        string name, string[] channels)
    {
        if (channels.Length == 0)
            return new ProfileApplyOutcome(false, false,
                "Select a device zone first — only zones the Neuro " +
                "Engine authorised can be controlled.");
        // Profile apply is an Apply, not a power switch: it
        // writes only from ConfirmedOn and never turns lighting
        // on silently. Zero controllable selected is explained.
        if (!App.State.Power.CanApply)
            return new ProfileApplyOutcome(false, false,
                App.State.Power.State ==
                    LightingPowerState.ConfirmedOff
                    ? "Turn lighting on before applying"
                    : "Lighting is not confirmed on, so the profile " +
                      "was not applied. Use the power control first.");
        var authorisedNow = App.State.EnabledChannels;
        if (!channels.Any(authorisedNow.Contains))
            return new ProfileApplyOutcome(false, false,
                "None of the selected zones is controllable right " +
                "now. Detected-only devices are never written, so " +
                "nothing was sent.");

        ProfileApplyOutcome? outcome = null;
        await RunQueuedAsync("Profile apply", async () =>
        {
            var s = App.State;
            var result = await App.Engine.ProfileApplyAsync(
                name, channels,
                OwnerOperationContext.Explicit("profile-apply"));
            var authorised = s.Detect?.ControllableChannels
                             ?? new List<string>();
            var confirmed = result.AppliedChannels
                .Where(c => channels.Contains(c) && authorised.Contains(c))
                .Distinct().ToList();

            if (confirmed.Count == 0)
            {
                s.ConfirmedApplyComplete = false;
                if (result.SafeMode) s.Truth.MarkConflict();
                outcome = new ProfileApplyOutcome(false, false,
                    result.Error ?? $"Profile \"{name}\" was not applied.");
                return;
            }

            var partial = !result.Ok || confirmed.Count < channels.Length ||
                          result.SkippedChannels.Count > 0;
            // One authoritative document (Sync + Settings): the
            // document completes the fields the engine did not
            // report; reported fields win. Without a document an
            // engine profile restores only when it is complete on
            // its own. Nothing is clamped, padded or mixed with
            // the current draft, and the legacy mirror is read
            // only through ProfileDocumentStore migration.
            var document = ProfileDocumentStore.Get(name);
            bool restored;
            if (result.Profile is not null && document is not null)
            {
                var merged = document.MergeEngineProfile(
                    result.Profile, out _);
                restored = merged is not null &&
                    merged.TryApplyToState(s, authorised,
                        s.Detect?.Effects, out _);
            }
            else if (result.Profile is not null)
            {
                restored = TryRestoreSavedProfile(result.Profile);
            }
            else if (document is not null)
            {
                restored = document.TryApplyToState(s, authorised,
                    s.Detect?.Effects, out _);
            }
            else
            {
                restored = false;
            }
            string message;
            if (restored)
            {
                s.Selected = confirmed.ToList();
                var request = s.Truth.BeginRequest(
                    s.Effect, s.Color, s.Brightness, s.Speed,
                    s.LightingEnabled, confirmed);
                if (s.Truth.Confirm(request, confirmed))
                {
                    s.Snapshot = s.Truth.Confirmed;
                    s.Applied = confirmed.ToList();
                    s.ConfirmedDraftSignature = DraftSignature();
                    s.ConfirmedApplyComplete = !partial;
                    // The restored draft is the confirmed look:
                    // a later power-off/on cycle restores exactly
                    // this, not an unconfirmed draft.
                    s.Power.NoteConfirmedOn(
                        PowerLook.FromDraft(s, confirmed), confirmed);
                }
                else
                {
                    s.Snapshot = null;
                    s.Applied = confirmed.ToList();
                    s.ConfirmedDraftSignature = null;
            s.ConfirmedApplyComplete = false;
                }
                message = partial
                    ? $"Applied \"{name}\" to {confirmed.Count} of " +
                      $"{channels.Length} channels — the rest were not confirmed."
                    : $"Applied \"{name}\" to {confirmed.Count} " +
                      $"channel{(confirmed.Count == 1 ? "" : "s")}.";
            }
            else
            {
                s.Selected = confirmed.ToList();
                s.Applied = confirmed.ToList();
                s.Snapshot = null;
                s.ConfirmedDraftSignature = null;
            s.ConfirmedApplyComplete = false;
                message =
                    $"Applied \"{name}\" to {confirmed.Count} " +
                    $"channel{(confirmed.Count == 1 ? "" : "s")}, but no " +
                    "usable saved look for it was returned, so the " +
                    "on-screen effect, colour and sliders were left as " +
                    "they are and may not match the lights.";
            }
            if (result.SafeMode) s.Truth.MarkConflict();
            s.LastApplyOk = !partial;
            s.LastApplyMessage = message;
            AppController.Notify();
            outcome = new ProfileApplyOutcome(true, partial, message);
        });
        return outcome ?? new ProfileApplyOutcome(false, false,
            "Profile apply was not run: the previous apply did not finish.");
    }

    // ---------- banner ----------

    public static void SyncBanner(Border border, TextBlock title, TextBlock detail,
        Button retry)
    {
        var banner = App.State.Banner;
        border.Visibility = banner is null ? Visibility.Collapsed : Visibility.Visible;
        if (banner is null) return;
        title.Text = banner.Title;
        detail.Text = banner.Detail ?? "";
        detail.Visibility = string.IsNullOrEmpty(banner.Detail)
            ? Visibility.Collapsed : Visibility.Visible;
        retry.Visibility = banner.Retry ? Visibility.Visible : Visibility.Collapsed;
    }

    /// <summary>Same as above, plus a dismiss button shown only for
    /// notices. The persistent safe-mode / controller-not-detected
    /// banners are not dismissible (Electron app-shell); every other
    /// BannerMessage is a notice. The page wires the click to clear
    /// App.State.Banner and Notify.</summary>
    public static void SyncBanner(Border border, TextBlock title, TextBlock detail,
        Button retry, Button dismiss)
    {
        SyncBanner(border, title, detail, retry);
        var banner = App.State.Banner;
        dismiss.Visibility = banner is not null &&
            banner.Title is not ("Safe mode is on" or "Controller not detected")
            ? Visibility.Visible : Visibility.Collapsed;
    }

    // ---------- outline icons (own stroke geometry, 24px grid) ----------

    // Mirrored from Styles/Icons.xaml (same geometry text):
    // XAML usages bind the PathGeometry resources, code-built
    // rows use these strings. Keep the two in sync - all 46
    // resources have a mirror here (31-icon system + IconSync
    // alias + 14 Native-only; docs/ICON-MAPPING-31.md). The
    // last 9 constants (ArrowLeft..Search) are UNUSED in
    // Native, exactly as in Electron (components/ui only);
    // they exist so the system is complete, not as dead
    // placements. Dot constants render at stroke diameter,
    // so call them with strokeWidth 2 only.
    // Motherboard board: outline + CPU socket + RAM slots + PCIe
    // slot. Never the keyboard icon, never a bare CPU chip.
    public const string MotherboardIcon =
        "M5,3 L19,3 A2,2 0,0 1,21 5 L21,19 A2,2 0,0 1,19 21 L5,21 A2,2 0,0 1,3 19 L3,5 A2,2 0,0 1,5 3 Z M7,7 L13,7 L13,13 L7,13 Z M16.5,6 L16.5,12 M19,6 L19,12 M6,17 L15,17 M6,19.5 L11,19.5";
    public const string CpuIcon =
        "M6,4 L18,4 A2,2 0,0 1,20 6 L20,18 A2,2 0,0 1,18 20 L6,20 A2,2 0,0 1,4 18 L4,6 A2,2 0,0 1,6 4 Z M9,9 L15,9 L15,15 L9,15 Z M15,2 L15,4 M15,20 L15,22 M9,2 L9,4 M9,20 L9,22 M2,15 L4,15 M2,9 L4,9 M20,15 L22,15 M20,9 L22,9";
    public const string CableIcon =
        "M7,4 L17,4 A2,2 0,0 1,19 6 L19,10 A2,2 0,0 1,17 12 L7,12 A2,2 0,0 1,5 10 L5,6 A2,2 0,0 1,7 4 Z M9.5,12 L9.5,15 L14.5,15 L14.5,12 M12,15 L12,20.5";
    public const string MemoryStickIcon =
        "M4,6 L20,6 A2,2 0,0 1,22 8 L22,16 A2,2 0,0 1,20 18 L4,18 A2,2 0,0 1,2 16 L2,8 A2,2 0,0 1,4 6 Z M6,12 L6.01,12 M10,12 L10.01,12 M14,12 L14.01,12 M18,12 L18.01,12 M6,18 L6,22 M10,18 L10,22 M14,18 L14,22 M18,18 L18,22 M8,2 L8,6 M12,2 L12,6 M16,2 L16,6";
    public const string KeyboardIcon =
        "M4,6 L20,6 A2,2 0,0 1,22 8 L22,16 A2,2 0,0 1,20 18 L4,18 A2,2 0,0 1,2 16 L2,8 A2,2 0,0 1,4 6 Z M6,10 L6.01,10 M10,10 L10.01,10 M14,10 L14.01,10 M18,10 L18.01,10 M6,14 L6.01,14 M18,14 L18.01,14 M9,14 L15,14";
    // Wheel is a true capsule (semicircular ends, radius =
    // half the width), centred x=12, bbox y 5.9-9.1, with
    // no connector lines merging it into the body split.
    public const string MouseIcon =
        "M12,2 L12,2 A7,7 0,0 1,19 9 L19,15 A7,7 0,0 1,12 22 A7,7 0,0 1,5 15 L5,9 A7,7 0,0 1,12 2 Z M12,6 L12,10";
    public const string HeadphonesIcon =
        "M3,14 L6,14 A2,2 0,0 1,8 16 L8,19 A2,2 0,0 1,6 21 L5,21 A2,2 0,0 1,3 19 L3,12 A9,9 0,0 1,21 12 L21,19 A2,2 0,0 1,19 21 L18,21 A2,2 0,0 1,16 19 L16,16 A2,2 0,0 1,18 14 L21,14";
    public const string HomeIcon =
        "M15,21 L15,13 A1,1 0,0 0,14 12 L10,12 A1,1 0,0 0,9 13 L9,21 M3,10 A2,2 0,0 1,3.71 8.47 L10.71,2.47 A2,2 0,0 1,13.29 2.47 L20.29,8.47 A2,2 0,0 1,21 10 L21,19 A2,2 0,0 1,19 21 L5,21 A2,2 0,0 1,3 19 Z";
    // Sync and Refresh share one two-arc geometry (nav vs
    // inline alias): two 150-degree arcs (r8, centre 12,12),
    // each ending exactly in its arrowhead corner
    // (18.93,8 / 5.07,16), arms 4.8 long, rotationally
    // symmetrical. No floating arrowheads.
    public const string SyncIcon =
        "M3,12 A9,9 0,0 1,12 3 A9.75,9.75 0,0 1,18.74 5.74 L21,8 M21,3 L21,8 L16,8 M21,12 A9,9 0,0 1,12 21 A9.75,9.75 0,0 1,5.26 18.26 L3,16 M8,16 L3,16 L3,21";
    public const string PaletteIcon =
        "M12,2 C6.5,2 2,6.5 2,12 C2,17.5 6.5,22 12,22 C12.93,22 13.65,21.25 13.65,20.31 C13.65,19.87 13.47,19.47 13.21,19.18 C12.92,18.89 12.77,18.53 12.77,18.06 A1.64,1.64 0,0 1,14.44 16.39 L16.44,16.39 C19.49,16.39 22,13.88 22,10.84 C21.97,6.01 17.46,2 12,2 Z M13.5,6.5 L13.51,6.5 M17.5,10.5 L17.51,10.5 M8.5,7.5 L8.51,7.5 M6.5,12.5 L6.51,12.5";
    // Shield semantics: ShieldCheck = verified / healthy /
    // success / protected only (Compatibility nav). The
    // outer shield is identical in ShieldAlert; only the
    // inner mark differs. See Assets/ICON-MANIFEST.md.
    public const string ShieldCheckIcon =
        "M12,3 L19.2,5.8 C19.2,12.8 16.8,17.6 12,20.8 C7.2,17.6 4.8,12.8 4.8,5.8 Z M8.6,12 L11,14.4 L15.8,9.6";
    // ShieldAlert = warning / conflict / blocked only
    // (global banner, Safe Mode). Never for success.
    public const string ShieldAlertIcon =
        "M12,3 L19.2,5.8 C19.2,12.8 16.8,17.6 12,20.8 C7.2,17.6 4.8,12.8 4.8,5.8 Z M12,8 L12,12 M12,16 L12.01,16";
    public const string SettingsIcon =
        "M12.22,2 L11.78,2 A2,2 0,0 0,9.78 4 L9.78,4.18 A2,2 0,0 1,8.78 5.91 L8.35,6.16 A2,2 0,0 1,6.35 6.16 L6.2,6.08 A2,2 0,0 0,3.47 6.81 L3.25,7.19 A2,2 0,0 0,3.98 9.92 L4.13,10.02 A2,2 0,0 1,5.13 11.74 L5.13,12.25 A2,2 0,0 1,4.13 13.99 L3.98,14.08 A2,2 0,0 0,3.25 16.81 L3.47,17.19 A2,2 0,0 0,6.2 17.92 L6.35,17.84 A2,2 0,0 1,8.35 17.84 L8.78,18.09 A2,2 0,0 1,9.78 19.82 L9.78,20 A2,2 0,0 0,11.78 22 L12.22,22 A2,2 0,0 0,14.22 20 L14.22,19.82 A2,2 0,0 1,15.22 18.09 L15.65,17.84 A2,2 0,0 1,17.65 17.84 L17.8,17.92 A2,2 0,0 0,20.53 17.19 L20.75,16.8 A2,2 0,0 0,20.02 14.07 L19.87,13.99 A2,2 0,0 1,18.87 12.25 L18.87,11.75 A2,2 0,0 1,19.87 10.01 L20.02,9.92 A2,2 0,0 0,20.75 7.19 L20.53,6.81 A2,2 0,0 0,17.8 6.08 L17.65,6.16 A2,2 0,0 1,15.65 6.16 L15.22,5.91 A2,2 0,0 1,14.22 4.18 L14.22,4 A2,2 0,0 0,12.22 2 Z M12,9 A3,3 0,1 0,12 15 A3,3 0,1 0,12 9 Z";
    public const string InfoIcon =
        "M12,2 A10,10 0,1 0,12 22 A10,10 0,1 0,12 2 Z M12,16 L12,12 M12,8 L12.01,8";
    // r9 centre (12,12), endpoints +/-50 degrees, stem
    // (12,3)-(12,11); bbox 3-21 both axes (slice D, was
    // r8 - read too small beside the other header icons).
    public const string PowerIcon =
        "M12,2 L12,12 M18.36,6.64 A9,9 0,1 1,5.64 6.64";
    public const string LayersIcon =
        "M12.83,2.18 A2,2 0,0 0,11.17 2.18 L2.6,6.08 A1,1 0,0 0,2.6 7.91 L11.18,11.82 A2,2 0,0 0,12.84 11.82 L21.42,7.92 A1,1 0,0 0,21.42 6.09 Z M22,17.65 L12.83,21.81 A2,2 0,0 1,11.17 21.81 L2,17.65 M22,12.65 L12.83,16.81 A2,2 0,0 1,11.17 16.81 L2,12.65";
    public const string FanIcon =
        "M12.00,12.00 C12.20,8.60 10.40,5.20 7.20,3.60 C10.60,3.10 14.20,5.40 12.00,12.00 Z M12.00,12.00 C15.40,12.20 18.80,10.40 20.40,7.20 C20.90,10.60 18.60,14.20 12.00,12.00 Z M12.00,12.00 C11.80,15.40 13.60,18.80 16.80,20.40 C13.40,20.90 9.80,18.60 12.00,12.00 Z M12.00,12.00 C8.60,11.80 5.20,13.60 3.60,16.80 C3.10,13.40 5.40,9.80 12.00,12.00 Z M10.4,12 A1.6,1.6 0,1 0,13.6 12 A1.6,1.6 0,1 0,10.4 12 Z";
    public const string RefreshIcon =
        "M3,12 A9,9 0,0 1,12 3 A9.75,9.75 0,0 1,18.74 5.74 L21,8 M21,3 L21,8 L16,8 M21,12 A9,9 0,0 1,12 21 A9.75,9.75 0,0 1,5.26 18.26 L3,16 M8,16 L3,16 L3,21";
    public const string ChevronDownIcon =
        "M6,9 L12,15 L18,9";
    public const string PlusIcon =
        "M5,12 L19,12 M12,5 L12,19";
    public const string XIcon =
        "M18,6 L6,18 M6,6 L18,18";
    public const string CheckIcon =
        "M20,6 L9,17 L4,12";
    public const string ActivityIcon =
        "M22,12 L18,12 L15,21 L9,3 L6,12 L2,12";
    public const string ZapIcon =
        "M13,2 L3,14 L12,14 L11,22 L21,10 L12,10 Z";
    public const string SunIcon =
        "M12,8 A4,4 0,1 0,12 16 A4,4 0,1 0,12 8 Z M12,2 L12,4 M12,20 L12,22 M4.93,4.93 L6.34,6.34 M17.66,17.66 L19.07,19.07 M2,12 L4,12 M20,12 L22,12 M6.34,17.66 L4.93,19.07 M19.07,4.93 L17.66,6.34";
    public const string GaugeIcon =
        "M12,14 L16,10 M3.34,19 A10,10 0,1 1,20.66 19";
    public const string WandSparklesIcon =
        "M4,20 L16.2,7.8 M18.2,3.4 L18.2,7.4 M16.2,5.4 L20.2,5.4 M8.6,5 L8.6,7.8 M7.2,6.4 L10,6.4";
    public const string SlidersHorizontalIcon =
        "M21,4 L14,4 M10,4 L3,4 M21,12 L12,12 M8,12 L3,12 M21,20 L16,20 M12,20 L3,20 M14,2 L14,6 M8,10 L8,14 M16,18 L16,22";
    // Counter-clockwise arc centred on (12,12), arrowhead
    // at the upper left; distinct from Refresh.
    public const string HistoryIcon =
        "M3,12 A9,9 0,1 0,12 3 A9.75,9.75 0,0 0,5.26 5.74 L3,8 M3,3 L3,8 L8,8 M12,7 L12,12 L16,14";
    // Reset (RotateCcw, slice G, Native-only - not in the
    // extraction 31, not in Electron; added at Dawood's
    // request for the Studio "Reset engine" chip): one
    // 300-degree CCW arc r9 centre (12,12), arrowhead
    // corner exactly on the arc endpoint (4.21,7.5), arms
    // 4.5 north/east, bbox 3-21 both axes, centre (12,12).
    // Distinct from History (r8.5 + hands) and Refresh
    // (two r8 arcs). Stroke 2, round caps/joins.
    public const string RotateCcwIcon =
        "M3,12 A9,9 0,1 0,12 3 A9.75,9.75 0,0 0,5.26 5.74 L3,8 M3,3 L3,8 L8,8";
    public const string HeartIcon =
        "M12,19.8 C4.2,14.4 3.2,7.6 7.6,5.4 C10,4.2 12,6.2 12,8.2 C12,6.2 14,4.2 16.4,5.4 C20.8,7.6 19.8,14.4 12,19.8 Z";
    public const string RectangleHorizontalIcon =
        "M4,6 L20,6 A2,2 0,0 1,22 8 L22,16 A2,2 0,0 1,20 18 L4,18 A2,2 0,0 1,2 16 L2,8 A2,2 0,0 1,4 6 Z";
    // Dots (here, Info, ShieldAlert, Palette) are 0.1-unit
    // round-cap segments, so a dot renders at stroke width
    // instead of a heavy stroked circle.
    public const string TriangleAlertIcon =
        "M21.73,18 L13.73,4 A2,2 0,0 0,10.27 4 L2.27,18 A2,2 0,0 0,4 21 L20,21 A2,2 0,0 0,21.73 18 Z M12,9 L12,13 M12,17 L12.01,17";
    public const string SparklesIcon =
        "M9.94,15.5 A2,2 0,0 0,8.5 14.06 L2.36,12.48 A0.5,0.5 0,0 1,2.36 11.52 L8.5,9.94 A2,2 0,0 0,9.94 8.5 L11.52,2.36 A0.5,0.5 0,0 1,12.48 2.36 L14.06,8.5 A2,2 0,0 0,15.5 9.94 L21.64,11.52 A0.5,0.5 0,0 1,21.64 12.48 L15.5,14.06 A2,2 0,0 0,14.06 15.5 L12.48,21.64 A0.5,0.5 0,0 1,11.52 21.64 Z M20,3 L20,7 M22,5 L18,5 M4,17 L4,19 M5,18 L3,18";
    public const string BookmarkIcon =
        "M19,21 L12,17 L5,21 L5,5 A2,2 0,0 1,7 3 L17,3 A2,2 0,0 1,19 5 Z";
    public const string DropletIcon =
        "M12,22 A7,7 0,0 0,19 15 C19,13 18,11.1 16,9.5 C14.5,8 12.5,6 12,3 C11.5,6 9.5,8 8,9.5 C6,11.1 5,13 5,15 A7,7 0,0 0,12 22 Z";
    public const string BlendIcon =
        "M9,2 A7,7 0,1 0,9 16 A7,7 0,1 0,9 2 Z M15,8 A7,7 0,1 0,15 22 A7,7 0,1 0,15 8 Z";
    public const string ChevronRightIcon =
        "M9,18 L15,12 L9,6";
    // Slice D additions completing the 31-icon system.
    // UNUSED in Native (no placement invented); see
    // docs/ICON-MAPPING-31.md for the semantics each one
    // must obey if it is ever placed.
    public const string ArrowLeftIcon =
        "M12,19 L5,12 L12,5 M19,12 L5,12";
    public const string ArrowRightIcon =
        "M12,5 L19,12 L12,19 M5,12 L19,12";
    public const string ChevronLeftIcon =
        "M15,18 L9,12 L15,6";
    public const string ChevronUpIcon =
        "M18,15 L12,9 L6,15";
    public const string CircleIcon =
        "M12,2 A10,10 0,1 0,12 22 A10,10 0,1 0,12 2 Z";
    public const string DotIcon =
        "M11,12 A1,1 0,1 0,13 12 A1,1 0,1 0,11 12 Z";
    public const string GripVerticalIcon =
        "M8,5 A1,1 0,1 0,10 5 A1,1 0,1 0,8 5 Z M14,5 A1,1 0,1 0,16 5 A1,1 0,1 0,14 5 Z M8,12 A1,1 0,1 0,10 12 A1,1 0,1 0,8 12 Z M14,12 A1,1 0,1 0,16 12 A1,1 0,1 0,14 12 Z M8,19 A1,1 0,1 0,10 19 A1,1 0,1 0,8 19 Z M14,19 A1,1 0,1 0,16 19 A1,1 0,1 0,14 19 Z";
    public const string MoreHorizontalIcon =
        "M4,12 A1,1 0,1 0,6 12 A1,1 0,1 0,4 12 Z M11,12 A1,1 0,1 0,13 12 A1,1 0,1 0,11 12 Z M18,12 A1,1 0,1 0,20 12 A1,1 0,1 0,18 12 Z";
    public const string SearchIcon =
        "M11,3 A8,8 0,1 0,11 19 A8,8 0,1 0,11 3 Z M21,21 L16.65,16.65";
    public const string CableAccentIcon =
        "M9,8 L9.01,8 M12,8 L12.01,8 M15,8 L15.01,8";
    public const string BulbAccentIcon =
        "M10.5,11 L12,13.4 L13.5,11 M12,2.2 L12,3.8 M5.6,5.2 L6.8,6.4 M18.4,5.2 L17.2,6.4 M3.4,10.6 L5.0,10.6 M19.0,10.6 L20.6,10.6";
    public const string SparklesAccentIcon =
        "M20,3 L20,7 M22,5 L18,5 M4,17 L4,19 M5,18 L3,18";
    public const string HistoryAccentIcon =
        "M12,7 L12,12 L16,14";
    public const string SlidersHorizontalAccentIcon =
        "M14,2 L14,6 M8,10 L8,14 M16,18 L16,22";
    public const string WandSparklesAccentIcon =
        "M13.2,10.8 L16.2,7.8 M18.2,3.4 L18.2,7.4 M16.2,5.4 L20.2,5.4 M8.6,5 L8.6,7.8 M7.2,6.4 L10,6.4";
    public const string GaugeAccentIcon =
        "M12,14 L16,10";
    public const string SunAccentIcon =
        "M12,8 A4,4 0,1 0,12 16 A4,4 0,1 0,12 8 Z";
    public const string FanAccentIcon =
        "M10.4,12 A1.6,1.6 0,1 0,13.6 12 A1.6,1.6 0,1 0,10.4 12 Z";
    public const string LayersAccentIcon =
        "M22,12.65 L12.83,16.81 A2,2 0,0 1,11.17 16.81 L2,12.65";
    public const string InfoAccentIcon =
        "M12,16 L12,12 M12,8 L12.01,8";
    public const string SettingsAccentIcon =
        "M12,9 A3,3 0,1 0,12 15 A3,3 0,1 0,12 9 Z";
    public const string ShieldCheckAccentIcon =
        "M9,12 L11,14 L15,10";
    public const string PaletteAccentIcon =
        "M13.5,6.5 L13.51,6.5 M17.5,10.5 L17.51,10.5 M8.5,7.5 L8.51,7.5 M6.5,12.5 L6.51,12.5";
    public const string SyncAccentIcon =
        "M12,9.4 L12,14.6 M9.4,12 L14.6,12";
    public const string HomeAccentIcon =
        "M9,21 L9,13 A1,1 0,0 1,10 12 L14,12 A1,1 0,0 1,15 13 L15,21 M16.5,5.0 L16.5,7.2";
    public const string MouseAccentIcon =
        "M12,6 L12,10";
    public const string KeyboardAccentIcon =
        "M6,10 L6.01,10 M10,10 L10.01,10 M14,10 L14.01,10 M18,10 L18.01,10 M9,14 L15,14";
    public const string MemoryStickAccentIcon =
        "M6,12 L6.01,12 M10,12 L10.01,12 M14,12 L14.01,12 M18,12 L18.01,12";
    public const string CpuAccentIcon =
        "M9,9 L15,9 L15,15 L9,15 Z";
    public const string BulbIcon =
        "M9.2,14.4 C7,12.4 7,6.2 12,6.2 C17,6.2 17,12.4 14.8,14.4 L14.2,16.4 L9.8,16.4 Z M10.2,18.8 L13.8,18.8";
    public const string MoonIcon =
        "M15.3,4.8 A8,8 0,1 0,17.1 18.7 C11.2,16 11.2,7.6 15.3,4.8 Z";

    /// <summary>Stroke icon in a fixed-size box, Electron style.
    /// The Path sits in a 24x24 Canvas inside the Viewbox (the
    /// CANVAS RULE in Styles/Icons.xaml): a bare Path would scale
    /// to its geometry bounds, losing grid padding and varying
    /// stroke weight per icon. With the Canvas, scale is exactly
    /// size/24 and the effective stroke is strokeWidth*size/24,
    /// like the Electron SVG, at every size (14-40px). Round
    /// caps/joins match the XAML usages. When strokeWidth is
    /// omitted (0), the system weight is chosen by size: 2 at
    /// nav/inline sizes (up to 20px, effective 1.17-1.67px),
    /// 1.5 at device sizes (24-40px, effective 1.50-2.50px).
    /// An explicit strokeWidth is always honoured - pass it
    /// where the system table differs from the size default:
    /// sidebar 22/2 in a 36 tile (per-icon optical 21-23,
    /// see Styles/Icons.xaml slice A table), top pill 18/2
    /// in a 28 tile (optical 17-19), compact 16/2, header
    /// 18-20/2, power
    /// 20-22/2, primary 18/2, secondary 16/2, device tile
    /// 24/1.5, large card 32-40/1.5, zone 20/1.5 (explicit,
    /// below), status 14-16/2, tooltip 14/2, dropdown 14/2,
    /// dialog close 18/2, empty 32-40/1.5. Dot icons
    /// (Dot/GripVertical/MoreHorizontal) are round-cap
    /// segments: stroke 2 only, or the dots shrink.</summary>
    public static Viewbox Icon(string data, double size, Brush stroke,
        double strokeWidth = 0)
    {
        if (strokeWidth <= 0) strokeWidth = size <= 20 ? 2 : 1.5;
        var canvas = new Canvas { Width = 24, Height = 24 };
        canvas.Children.Add(new Microsoft.UI.Xaml.Shapes.Path
        {
            Data = (Geometry)Microsoft.UI.Xaml.Markup.XamlBindingHelper
                .ConvertValue(typeof(Geometry), data),
            // All icons pure white (Dawood, 2026-12-17).
            Stroke = Res("WhiteBrush"),
            StrokeThickness = strokeWidth,
            StrokeStartLineCap = PenLineCap.Round,
            StrokeEndLineCap = PenLineCap.Round,
            StrokeLineJoin = PenLineJoin.Round,
            Fill = new SolidColorBrush(Microsoft.UI.Colors.Transparent)
        });
        return new Viewbox
        {
            Width = size,
            Height = size,
            Stretch = Stretch.Uniform,
            HorizontalAlignment = HorizontalAlignment.Center,
            VerticalAlignment = VerticalAlignment.Center,
            Child = canvas
        };
    }

    /// <summary>200ms ease-out cubic-bezier(0,0,0.2,1) spline animation,
    /// the native equivalent of the Electron transition.</summary>
    public static void Animate(DependencyObject target, string property,
        double to, int milliseconds = 200)
    {
        // Reduced motion: settle instantly instead of animating.
        try
        {
            if (!new Windows.UI.ViewManagement.UISettings()
                    .AnimationsEnabled)
                milliseconds = 1;
        }
        catch { /* keep the requested duration */ }
        var anim = new DoubleAnimationUsingKeyFrames();
        anim.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(milliseconds)),
            Value = to,
            KeySpline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.01, 0), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) }
        });
        Storyboard.SetTarget(anim, target);
        Storyboard.SetTargetProperty(anim, property);
        var storyboard = new Storyboard();
        storyboard.Children.Add(anim);
        storyboard.Begin();
    }


    /// <summary>Proper display name for a raw zone id (onboard / argb-header-1 / argb1).</summary>
    public static string ZoneDisplayName(string? zone)
    {
        var z = (zone ?? "").Trim().ToLowerInvariant();
        if (z is "onboard" or "motherboard" or "mainboard") return "Motherboard";
        var m = System.Text.RegularExpressions.Regex.Match(z, @"^(?:argb[-_ ]?header[-_ ]?|argb|header[-_ ]?)(\d+)$");
        if (m.Success) return $"ARGB Header {m.Groups[1].Value}";
        if (z == "peripherals") return "Peripherals";
        return zone ?? "";
    }

    // ---------- real-detect grouping (never invents a device) ----------

    private static bool Mentions(HeaderInfo h, params string[] words) =>
        words.Any(w =>
            h.Key.Contains(w, StringComparison.OrdinalIgnoreCase) ||
            h.Label.Contains(w, StringComparison.OrdinalIgnoreCase));

    /// <summary>
    /// Channels the Motherboard row toggles, Electron semantics:
    /// the onboard/motherboard channels when the board has its own
    /// controllable lights, otherwise the ARGB headers (the lights
    /// this motherboard actually has), so they switch together.
    /// Only engine-authorised channels, ever.
    /// </summary>
    public static List<string> MotherboardChannels()
    {
        var d = App.State.Detect;
        if (d is null) return new List<string>();
        // Backend authorises onboard as a channel, not a header row.
        if (d.ControllableChannels.Contains("onboard"))
            return new List<string> { "onboard" };
        var own = d.Headers
            .Where(h => Mentions(h, "motherboard", "mainboard", "onboard")
                        && d.ControllableChannels.Contains(h.Key))
            .Select(h => h.Key).Distinct().ToList();
        return own.Count > 0 ? own : ArgbChannels();
    }

    /// <summary>Working ARGB headers only (Dawood, 2026-12-16):
    /// a header is shown only when the engine reports it
    /// controllable AND authorises its channel. 2 working = 2
    /// shown, more working = more shown; non-working headers
    /// never appear.</summary>
    public static List<HeaderInfo> ArgbHeaders()
    {
        var d = App.State.Detect;
        if (d is null) return new List<HeaderInfo>();
        return d.Headers.Where(h => Mentions(h, "argb", "header")
            && h.Controllable
            && d.ControllableChannels.Contains(h.Key)).ToList();
    }

    /// <summary>Controllable ARGB header channels.</summary>
    public static List<string> ArgbChannels()
    {
        var d = App.State.Detect;
        if (d is null) return new List<string>();
        return ArgbHeaders()
            .Where(h => d.ControllableChannels.Contains(h.Key))
            .Select(h => h.Key).Distinct().ToList();
    }

    /// <summary>RAM modules the engine reported (detected only,
    /// never controlled). Category first; the DIMM detail is the
    /// fallback because real module names are part numbers
    /// (e.g. G.SKILL F5-...), not the word "RAM".</summary>
    public static List<NamedDevice> RamDevices() =>
        App.State.Detect?.Devices
            .Where(d => d.Present &&
                        (d.Category.Equals("ram",
                             StringComparison.OrdinalIgnoreCase) ||
                         d.Name.StartsWith("RAM",
                             StringComparison.OrdinalIgnoreCase) ||
                         d.Detail.Contains("DIMM",
                             StringComparison.OrdinalIgnoreCase)))
            .ToList() ?? new List<NamedDevice>();

    /// <summary>One line for a RAM pair/kit: identical sticks are
    /// shown once with their count, never repeated per stick.
    /// "G.SKILL F5-6000J3636F16G · 2 × 16 GB", not the same module
    /// text twice. Different modules stay separate groups.</summary>
    public static string RamPairText(List<NamedDevice> ram)
    {
        var groups = ram
            .GroupBy(r => r.Name.Trim(),
                     StringComparer.OrdinalIgnoreCase)
            .Select(g =>
            {
                var capacity = g
                    .Select(r => System.Text.RegularExpressions.Regex
                        .Match(r.Detail, @"(\d+(?:\.\d+)?)\s*GB",
                               System.Text.RegularExpressions.RegexOptions.IgnoreCase))
                    .FirstOrDefault(m => m.Success)?.Groups[1].Value;
                var count = g.Count();
                var text = g.Key;
                if (count > 1 && capacity is not null)
                    text += $" \u00b7 {count} \u00d7 {capacity} GB";
                else if (count > 1)
                    text += $" \u00d7{count}";
                else if (capacity is not null)
                    text += $" \u00b7 {capacity} GB";
                return text;
            })
            .Where(t => !string.IsNullOrWhiteSpace(t));
        return string.Join(", ", groups);
    }

    /// <summary>Keyboard / mouse / headphones the engine reported present.</summary>
    public static List<NamedDevice> PeripheralDevices() =>
        App.State.Detect?.Devices
            .Where(d => d.Present &&
                        // Engine category decides the group. A
                        // motherboard/RAM/GPU row must never land
                        // in Mouse & Keyboard with a keyboard icon.
                        (d.Category is "keyboard" or "mouse" or
                             "headset" or "headphones" or "mousepad" ||
                         (string.IsNullOrWhiteSpace(d.Category) &&
                          (d.Name.Contains("MS68", StringComparison.OrdinalIgnoreCase) ||
                           d.Name.Contains("Model O", StringComparison.OrdinalIgnoreCase) ||
                           d.Name.Contains("keyboard", StringComparison.OrdinalIgnoreCase) ||
                           d.Name.Contains("mouse", StringComparison.OrdinalIgnoreCase) ||
                           d.Name.Contains("headphone", StringComparison.OrdinalIgnoreCase) ||
                           d.Name.Contains("headset", StringComparison.OrdinalIgnoreCase) ||
                           d.Name.Contains("mousepad", StringComparison.OrdinalIgnoreCase)))))
            .ToList() ?? new List<NamedDevice>();

    /// <summary>Grouped peripheral channel is controllable only when
    /// the engine explicitly authorised it. Detection alone (including
    /// PENDING CAPTURE devices) is never control and never Active.</summary>
    public static bool PeripheralsControllable() =>
        App.State.Detect?.ControllableChannels.Contains("peripherals") == true;

    /// <summary>Category from the reported name: keyboard/mouse/headset.</summary>
    public static string PeripheralCategory(NamedDevice device)
    {
        if (device.Category is "keyboard" or "mouse" or "headset" or
            "mousepad")
            return device.Category;
        if (device.Category == "headphones") return "headset";
        if (device.Name.Contains("mousepad", StringComparison.OrdinalIgnoreCase) ||
            device.Name.Contains("mouse pad", StringComparison.OrdinalIgnoreCase))
            return "mousepad";
        if (device.Name.Contains("Model O", StringComparison.OrdinalIgnoreCase) ||
            device.Name.Contains("mouse", StringComparison.OrdinalIgnoreCase))
            return "mouse";
        if (device.Name.Contains("headphone", StringComparison.OrdinalIgnoreCase) ||
            device.Name.Contains("headset", StringComparison.OrdinalIgnoreCase))
            return "headset";
        if (device.Name.Contains("MS68", StringComparison.OrdinalIgnoreCase) ||
            device.Name.Contains("keyboard", StringComparison.OrdinalIgnoreCase))
            return "keyboard";
        // Never guess keyboard for an unknown/motherboard/RAM row.
        return string.IsNullOrWhiteSpace(device.Category)
            ? "peripheral" : device.Category.ToLowerInvariant();
    }

    public static string ArgbSubtitle()
    {
        var d = App.State.Detect;
        if (d is null) return "Detecting\u2026";
        var headers = ArgbHeaders();
        if (headers.Count == 0) return "Not detected";
        return $"{headers.Count} header{(headers.Count == 1 ? "" : "s")} detected";
    }

    // ---------- swatches ----------

    /// <summary>
    /// Design swatches at pitch 44 (32px disc, offset selection
    /// ring: 40px ring with a 2px gap, Electron ring-2
    /// ring-offset-2), shown in their exact design colour.
    /// Picking one stores the inverse base colour under the
    /// current colour-engine settings (like the picker), so
    /// preview/Apply aim at the exact swatch colour without
    /// resetting any slider. The panel spacing is owned by the
    /// caller; cells carry the pitch themselves.
    /// </summary>
    public static void BuildSwatches(StackPanel panel,
        Canvas ringCanvas, Action onPicked)
    {
        panel.Children.Clear();
        FrameworkElement? selectedCell = null;
        foreach (var hex in AppState.Swatches)
        {
            // Selection follows the draft colour the moment it is
            // clicked, before Apply is ever pressed.
            var selected = string.Equals(
                ColourEngine.ApplyHex(App.State.Color, App.State),
                hex, StringComparison.OrdinalIgnoreCase);
            var cell = new Grid
            {
                Width = 44,
                Height = 44,
                Background = new SolidColorBrush(
                    Microsoft.UI.Colors.Transparent),
                Tag = hex,
                RenderTransform = new ScaleTransform { CenterX = 22, CenterY = 22 }
            };
            if (selected) selectedCell = cell;
            cell.Children.Add(new Ellipse
            {
                Width = 32,
                Height = 32,
                HorizontalAlignment = HorizontalAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center,
                Fill = new SolidColorBrush(
                    ParseHex(hex))
            });
            // Hover scale 1.10, 200ms ease-out.
            cell.PointerEntered += (sender, _) =>
            {
                if (sender is Grid g && g.RenderTransform is ScaleTransform tr)
                {
                    Animate(tr, "ScaleX", 1.1);
                    Animate(tr, "ScaleY", 1.1);
                }
            };
            cell.PointerExited += (sender, _) =>
            {
                if (sender is Grid g && g.RenderTransform is ScaleTransform tr)
                {
                    Animate(tr, "ScaleX", 1.0);
                    Animate(tr, "ScaleY", 1.0);
                }
            };
            cell.PointerPressed += (sender, _) =>
            {
                if (sender is Grid g && g.Tag is string color)
                {
                    App.State.ExactColourMode = true;
                    App.State.Color = ColourEngine.BaseHexForEffective(
                        ColourEngine.HexToRgb(color), App.State);
                    NoteDraftEdited();
                    // White selection circle moves to the clicked
                    // colour immediately (e.g. Static), not after
                    // Apply: place it on this cell now, before the
                    // rebuild that onPicked triggers.
                    MoveSelectionRing(ringCanvas, g);
                    onPicked();
                }
            };
            panel.Children.Add(cell);
        }
        // The white ring slides to the newly selected colour.
        MoveSelectionRing(ringCanvas, selectedCell, animate: false);
    }

    // ---------- device zones ----------

    /// <summary>
    /// Device Zones from the engine's real detect result, Electron
    /// device-zones shape: a Motherboard row (model as its detail,
    /// toggling the onboard channels or, with no onboard lights,
    /// the ARGB headers together) plus one row per reported header
    /// with the status shown separately and a sync
    /// enable/disable toggle (the LED count box was removed,
    /// Dawood 2026-12-17). Row click (or Enter/Space) toggles
    /// the same selection as the switch.
    /// Selecting applies immediately through the controller,
    /// deselecting restores, a failure rolls back with a banner.
    /// Detected-only rows stay
    /// visible, dimmed, and cannot be toggled.
    /// </summary>
    public static void BuildZones(StackPanel panel)
    {
        panel.Children.Clear();
        var s = App.State;
        var detect = s.Detect;
        if (detect is null)
        {
            panel.Children.Add(Muted("Detecting hardware…"));
            return;
        }
        if (detect.Headers.Count == 0 && detect.MotherboardModel is null)
        {
            panel.Children.Add(Muted(detect.BackendUnavailable
                ? "Neuro Engine unavailable. No zones can be controlled."
                : "No lighting zones were reported by the Neuro Engine."));
            return;
        }

        // Motherboard row selects/unselects every channel it
        // covers (its ARGB headers when the board has no onboard
        // lights), so the whole device zone syncs/unsyncs
        // together. Selection is local only; it never writes
        // and never turns lighting on.
        var motherboardChannels = MotherboardChannels();
        var hasMotherboardRow = detect.MotherboardModel is not null ||
            detect.Headers.Any(h =>
                Mentions(h, "motherboard", "mainboard", "onboard"));
        if (hasMotherboardRow)
        {
            panel.Children.Add(ZoneRow(
                name: "Motherboard",
                detail: detect.MotherboardName ?? detect.MotherboardModel ?? "Onboard lighting",
                icon: CpuIcon,
                channels: motherboardChannels,
                controllable: motherboardChannels.Count > 0,
                statusOverride: motherboardChannels.Count > 0 ? null : "Not verified",
                header: null));
        }
        // Only working headers get a zone row; a header the
        // engine does not authorise is not shown at all.
        foreach (var header in detect.Headers.Where(h =>
                     h.Controllable &&
                     detect.ControllableChannels.Contains(h.Key)))
        {
            var authorised = true;
            var detail = "Lighting header";
            panel.Children.Add(ZoneRow(
                name: header.Label,
                detail: detail,
                icon: Mentions(header, "motherboard", "mainboard", "onboard")
                    ? CpuIcon : FanIcon,
                channels: authorised
                    ? new List<string> { header.Key }
                    : new List<string>(),
                controllable: authorised,
                statusOverride: authorised
                    ? null
                    : string.IsNullOrWhiteSpace(header.Status)
                        ? "Not verified" : header.Status,
                header: header));
        }
    }

    private static Border ZoneRow(string name, string detail, string icon,
        List<string> channels, bool controllable, string? statusOverride,
        HeaderInfo? header)
    {
        var s = App.State;
        var selected = controllable && channels.Count > 0 &&
                       channels.All(c => s.Selected.Contains(c));
        var anySelected = controllable &&
                          channels.Any(c => s.Selected.Contains(c));
        var synced = controllable && channels.Count > 0 &&
                     channels.All(IsChannelSynced);
        var anySynced = controllable && channels.Any(IsChannelSynced);
        var (statusText, statusActive) = statusOverride is not null
            ? (statusOverride, false)
            : synced ? ("Synced", true)
            : anySynced ? ("Partially synced", true)
            : s.Power.State == LightingPowerState.ConfirmedOff
                ? ("Off", false)
            : s.Power.State == LightingPowerState.Unavailable
                ? ("Unavailable", false)
            : s.Power.IsPending ? (s.Power.Label, false)
            : selected ? ("Selected", false)
            : anySelected ? ("Partially selected", false)
            : ("Not selected", false);
        // Dawood (2026-12-17): the state beside the light button
        // reads Selected / Non Selected and Synchronize /
        // Non Synchronize, exactly the current state.
        var selectedText = selected ? "Selected"
            : anySelected ? "Partially Selected" : "Non Selected";
        var syncText = synced ? "Synchronize"
            : anySynced ? "Partially Synchronize" : "Non Synchronize";

        var row = new Border
        {
            MinHeight = 64,
            CornerRadius = new CornerRadius(12),
            Padding = new Thickness(12, 8, 12, 8),
            // Outer line like the other boxes (Dawood,
            // 2026-12-17): it was transparent, so the row had
            // no outline at all.
            Background = Res("SecondaryBrush"),
            BorderBrush = Res("BorderBrush"),
            BorderThickness = new Thickness(1),
            Opacity = controllable ? 1 : 0.7,
            IsTabStop = controllable
        };
        AutomationProperties.SetName(row,
            controllable
                ? $"{(selected ? "Deselect" : "Select")} {name}. {detail}. {statusText}"
                : $"{name}. {detail}. {statusText}");
        var grid = new Grid { ColumnSpacing = 16 };
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.ColumnDefinitions.Add(new ColumnDefinition
            { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        var tile = new Border
        {
            Width = 36,
            Height = 36,
            CornerRadius = new CornerRadius(12),
            Background = Res("SecondaryBrush"),
            BorderBrush = Res("IconTileBorderBrush"),
            BorderThickness = new Thickness(1),
            VerticalAlignment = VerticalAlignment.Center,
            // Zone tile 20/1.5 (system table), not the 20px
            // default of 2 - device glyphs stay lighter.
            Child = Icon(icon, 20, Res("PrimaryBrush"), 1.5)
        };
        ((Viewbox)tile.Child).HorizontalAlignment = HorizontalAlignment.Center;
        ((Viewbox)tile.Child).VerticalAlignment = VerticalAlignment.Center;
        Grid.SetColumn(tile, 0);
        grid.Children.Add(tile);

        var stack = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
        stack.Children.Add(new TextBlock
        {
            Text = name,
            FontSize = 16,
            LineHeight = 21,
            MaxLines = 1,
            FontWeight = FontWeights.Medium,
            Foreground = Res("TextBrush"),
            TextTrimming = TextTrimming.CharacterEllipsis
        });
        var detailText = new TextBlock
        {
            Text = detail,
            FontSize = 13,
            LineHeight = 18,
            MaxLines = 1,
            Foreground = Res("MutedBrush"),
            TextTrimming = TextTrimming.CharacterEllipsis
        };
        ToolTipService.SetToolTip(detailText, detail);
        stack.Children.Add(detailText);
        Grid.SetColumn(stack, 1);
        grid.Children.Add(stack);

        var status = new StackPanel
        {
            Spacing = 2,
            VerticalAlignment = VerticalAlignment.Center
        };
        foreach (var (text, active) in new[]
                 {
                     (selectedText, selected || anySelected),
                     (syncText, synced || anySynced)
                 })
        {
            var line = new StackPanel
            {
                Orientation = Orientation.Horizontal,
                Spacing = 8
            };
            line.Children.Add(new Ellipse
            {
                Width = 9,
                Height = 9,
                Fill = Res(active ? "SuccessBrush" : "BorderBrush"),
                VerticalAlignment = VerticalAlignment.Center
            });
            line.Children.Add(new TextBlock
            {
                Text = text,
                FontSize = 13,
                LineHeight = 18,
                MaxLines = 1,
                Foreground = Res("MutedBrush"),
                VerticalAlignment = VerticalAlignment.Center
            });
            status.Children.Add(line);
        }
        Grid.SetColumn(status, 2);
        grid.Children.Add(status);

        // Light button, no toggle and no ON/OFF text (Dawood,
        // 2026-12-17): a bulb symbol only, green while the
        // channel is selected, dark while it is not. Same
        // QueueSelect/QueueDeselect route as row click, so
        // state save/restore and Applied/Apply to device
        // behave exactly as before.
        if (controllable && channels.Count > 0)
        {
            var syncButton = new Button
            {
                Width = 52,
                Height = 40,
                MinWidth = 52,
                MinHeight = 40,
                Padding = new Thickness(0),
                CornerRadius = new CornerRadius(12),
                Style = (Style)Application.Current.Resources[
                    "SecondaryButtonStyle"],
                Background = Res(selected
                    ? "SuccessBrush" : "SecondaryBrush"),
                BorderBrush = Res(selected
                    ? "SuccessBrush" : "BorderBrush"),
                BorderThickness = new Thickness(1),
                VerticalAlignment = VerticalAlignment.Center,
                HorizontalAlignment = HorizontalAlignment.Right,
                Content = Icon(BulbIcon, 22, Res("WhiteBrush"), 2)
            };
            AutomationProperties.SetName(syncButton,
                $"Sync {name}");
            ToolTipService.SetToolTip(syncButton, selected
                ? $"{name} is selected. Activate to exclude it."
                : $"{name} is not selected. Activate to include it.");
            syncButton.Click += async (_, _) =>
            {
                if (channels.All(c =>
                        App.State.Selected.Contains(c)))
                    await QueueDeselectAsync(channels.ToArray());
                else
                    await QueueSelectAsync(channels.ToArray());
            };
            Grid.SetColumn(syncButton, 3);
            grid.Children.Add(syncButton);
        }
        if (controllable && channels.Count > 0)
        {
            async void Toggle()
            {
                if (channels.All(c => App.State.Selected.Contains(c)))
                    await QueueDeselectAsync(channels.ToArray());
                else
                    await QueueSelectAsync(channels.ToArray());
            }
            row.PointerPressed += (_, e) =>
            {
                if (e.OriginalSource is DependencyObject source &&
                    (FindAncestor<TextBox>(source) is not null ||
                     FindAncestor<Button>(source) is not null))
                    return;
                row.Background = Res("SecondaryBrush");
                Toggle();
            };
            row.PointerReleased += (_, _) => row.Background = Res("AccentBrush");
            row.PointerEntered += (_, _) => { row.Background = Res("AccentBrush"); row.BorderBrush = Res("Primary60Brush"); };
            row.PointerExited += (_, _) => { row.Background = Res("SecondaryBrush"); row.BorderBrush = Res("BorderBrush"); };
            // Subtle purple focus ring; instant, reduced-motion safe.
            row.GotFocus += (_, _) => row.BorderBrush = Res("PrimaryBrush");
            row.LostFocus += (_, _) =>
                row.BorderBrush = Res("BorderBrush");
            row.KeyDown += (_, e) =>
            {
                if (e.Key is VirtualKey.Enter or VirtualKey.Space)
                {
                    Toggle();
                    e.Handled = true;
                }
            };
        }

        row.Child = grid;
        return row;
    }

    public static T? FindAncestor<T>(DependencyObject? node)
        where T : DependencyObject
    {
        while (node is not null)
        {
            if (node is T match) return match;
            node = VisualTreeHelper.GetParent(node);
        }
        return null;
    }


    public static TextBlock Muted(string text) => new()
    {
        Text = text,
        FontSize = 13,
        Foreground = Res("MutedBrush"),
        TextWrapping = TextWrapping.Wrap
    };

    public static Border Card(StackPanel content, double padding = 20) => new()
    {
        Style = (Style)Application.Current.Resources["GlowCardStyle"],
        Padding = new Thickness(padding),
        Child = content
    };

    // ---------- profile look mirror (legacy, write-compat) ----------
    // The authoritative local look is the LightingProfileDocument
    // in ProfileDocumentStore (Sync + Settings write it; profile
    // apply restores from it). This legacy mirror is still written
    // alongside it for compatibility and is read back only through
    // ProfileDocumentStore's all-or-nothing migration.
    // Writes are atomic (AtomicFileStore) and both directions are
    // validated whole: colour strict, gains exactly three in
    // range. A legacy gradient mirror (old Stops/CustomMode
    // fields, gradient effect name) restores as Static with the
    // stops ignored (gradient feature removed in v1.9).
    public sealed class ProfileLook
    {
        public string Effect { get; set; } = "";
        public string Color { get; set; } = "#A020F0";
        public int Brightness { get; set; } = 100;
        public int Speed { get; set; } = 50;
        public int Hue { get; set; }
        public int Sat { get; set; } = 50;
        public int Light { get; set; } = 50;
        public int Gamma { get; set; } = 100;
        public int[] Gains { get; set; } = { 100, 100, 100 };
        // Legacy gradient flag (removed in v1.9): parsed from an
        // old mirror so it can fall back to Static; new mirrors
        // write false. Old Stops are unknown-field ignored.
        public bool CustomMode { get; set; }
        public List<string> Selected { get; set; } = new();
        public bool Enabled { get; set; } = true;
    }

    private static string ProfileMirrorPath => System.IO.Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "NRGB-WinUI", "profile-looks.json");

    private static bool IsValidLook(ProfileLook look) =>
        (look.CustomMode ||
         look.Effect is "Gradient" or "CustomRainbow" or
             "MultiColour" ||
         (Enum.TryParse<EffectId>(look.Effect, out var parsed) &&
          Enum.IsDefined(parsed) &&
          parsed.ToString() == look.Effect)) &&
        EffectRegistry.IsValidColour(look.Color) &&
        look.Brightness is >= 0 and <= 100 &&
        look.Speed is >= 0 and <= 100 &&
        look.Hue is >= 0 and <= 360 &&
        look.Sat is >= 0 and <= 100 &&
        look.Light is >= 0 and <= 100 &&
        look.Gamma is >= 50 and <= 150 &&
        look.Gains is { Length: 3 } &&
        look.Gains.All(g => g is >= 50 and <= 150);

    private static Dictionary<string, ProfileLook> ReadProfileMirrors()
    {
        try
        {
            var loaded = AtomicFileStore.ReadJsonWithRecovery(
                ProfileMirrorPath,
                NrgbJsonContext.Default.DictionaryStringProfileLook);
            return loaded is null
                ? new Dictionary<string, ProfileLook>(
                    StringComparer.OrdinalIgnoreCase)
                : new Dictionary<string, ProfileLook>(loaded,
                    StringComparer.OrdinalIgnoreCase);
        }
        catch
        {
            return new Dictionary<string, ProfileLook>(
                StringComparer.OrdinalIgnoreCase);
        }
    }

    private static void WriteProfileMirrors(
        Dictionary<string, ProfileLook> mirrors)
    {
        try
        {
            AtomicFileStore.WriteJsonAtomic(
                ProfileMirrorPath, mirrors,
                NrgbJsonContext.Default.DictionaryStringProfileLook);
        }
        catch
        {
            // Mirror is best-effort; the engine profile is the real save.
        }
    }

    public static void SaveProfileMirror(string name)
    {
        var s = App.State;
        var look = new ProfileLook
        {
            Effect = s.Effect.ToString(),
            Color = s.Color,
            Brightness = s.Brightness,
            Speed = s.Speed,
            Hue = 0,
            Sat = s.ColourSaturation,
            Light = s.ColourLightness,
            Gamma = s.Gamma,
            Gains = new[] { s.RedGain, s.GreenGain, s.BlueGain },
            CustomMode = false,
            Selected = s.Selected.ToList(),
            Enabled = s.LightingEnabled
        };
        // An invalid look is never mirrored: restoring it later
        // would have to guess at the missing pieces.
        if (!IsValidLook(look)) return;
        var mirrors = ReadProfileMirrors();
        mirrors[name] = look;
        WriteProfileMirrors(mirrors);
    }

    public static ProfileLook? LoadProfileMirror(string name) =>
        ReadProfileMirrors().TryGetValue(name, out var look) &&
        IsValidLook(look)
            ? look
            : null;

    public static void RemoveProfileMirror(string name)
    {
        var mirrors = ReadProfileMirrors();
        if (mirrors.Remove(name)) WriteProfileMirrors(mirrors);
    }

    /// <summary>Restore a validated mirror look. False (and no
    /// state change at all) when the look is invalid.</summary>
    public static bool TryRestoreProfileLook(ProfileLook look)
    {
        if (!IsValidLook(look)) return false;
        var s = App.State;
        // Legacy gradient mirror falls back to Static.
        s.Effect = look.CustomMode ||
                look.Effect is "Gradient" or "CustomRainbow" or
                    "MultiColour"
            ? EffectId.Static
            : Enum.Parse<EffectId>(look.Effect);
        s.Color = look.Color;
        s.Brightness = look.Brightness;
        s.Speed = look.Speed;
        s.HueShift = 0; // saved hue ignored (feature removed)
        s.ExactColourMode = true;
        s.ColourSaturation = look.Sat;
        s.ColourLightness = look.Light;
        s.Gamma = look.Gamma;
        s.RedGain = look.Gains[0];
        s.GreenGain = look.Gains[1];
        s.BlueGain = look.Gains[2];
        // Never resurrect a channel the engine has not authorised now.
        var authorised = s.Detect?.ControllableChannels ?? new List<string>();
        s.Selected = look.Selected
            .Where(c => authorised.Contains(c)).Distinct().ToList();
        // look.Enabled is a saved preference, not confirmed
        // power state; the power machine is not moved here.
        return true;
    }

    public static void RestoreProfileLook(ProfileLook look) =>
        TryRestoreProfileLook(look);

    /// <summary>
    /// Restore the screen from a complete engine-returned profile
    /// with no local document to complete it. Every numeric must
    /// be present and in the UI/document ranges (hue 0-360,
    /// gamma/gains 50-150); out-of-range values refuse the whole
    /// restore, never clamped or wrapped. Aliases resolve like
    /// Electron (incl. "wave" -&gt; Rainbow Wave); an unknown effect
    /// refuses with no state change. A legacy gradient profile
    /// (gradient feature removed in v1.9) restores as Static: its
    /// colors[] are ignored and the current draft colour is kept
    /// when the profile carries no single colour.
    /// </summary>
    public static bool TryRestoreSavedProfile(SavedProfileInfo profile)
    {
        var s = App.State;
        var legacyGradient =
            EffectRegistry.IsLegacyGradientName(profile.Effect) ||
            profile.Colors.Count > 0;
        if (!legacyGradient &&
            !EffectRegistry.IsValidColour(profile.Color))
            return false;
        if (profile.Color is not null &&
            !EffectRegistry.IsValidColour(profile.Color))
            return false;
        if (profile.Brightness is not (>= 0 and <= 100) ||
            profile.Speed is not (>= 0 and <= 100) ||
            profile.HueShift is not (>= 0 and <= 360) ||
            profile.ColourSaturation is not (>= 0 and <= 100) ||
            profile.ColourLightness is not (>= 0 and <= 100) ||
            profile.Gamma is not (>= 50 and <= 150) ||
            profile.RedGain is not (>= 50 and <= 150) ||
            profile.GreenGain is not (>= 50 and <= 150) ||
            profile.BlueGain is not (>= 50 and <= 150))
            return false;
        var effect = legacyGradient
            ? EffectId.Static
            : EffectRegistry.EffectIdFromProfile(
                profile.Effect, s.Detect?.Effects);
        if (effect is null) return false;

        s.Effect = effect.Value;
        if (profile.Color is not null) s.Color = profile.Color;
        s.Brightness = profile.Brightness.Value;
        s.Speed = profile.Speed.Value;
        s.HueShift = 0; // saved hue ignored (feature removed)
        s.ExactColourMode = true;
        s.ColourSaturation = profile.ColourSaturation.Value;
        s.ColourLightness = profile.ColourLightness.Value;
        s.Gamma = profile.Gamma.Value;
        s.RedGain = profile.RedGain.Value;
        s.GreenGain = profile.GreenGain.Value;
        s.BlueGain = profile.BlueGain.Value;
        return true;
    }


    // ---------- Local profile-document dialogs & pickers ----------

    public static List<string> MergeProfileList(
        IReadOnlyList<string> engineProfiles,
        IReadOnlyDictionary<string, LightingProfileDocument> localDocs)
    {
        var all = new List<string>();
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var name in engineProfiles.Concat(localDocs.Keys))
        {
            if (string.IsNullOrWhiteSpace(name) || name.Length > 64) continue;
            if (seen.Add(name)) all.Add(name);
            if (all.Count >= ProfileDocumentStore.MaxProfiles) break;
        }
        return all
            .OrderByDescending(n => string.Equals(n, "last", StringComparison.OrdinalIgnoreCase))
            .ThenByDescending(n => localDocs.TryGetValue(n, out var d) && d.Favourite)
            .ThenBy(n => n, StringComparer.OrdinalIgnoreCase)
            .ToList();
    }

    public static async Task<string?> PromptProfileNameAsync(
        XamlRoot xamlRoot, string title, string primaryText,
        string initialName, string? note = null)
    {
        var nameBox = new TextBox
        {
            Text = initialName,
            PlaceholderText = "Profile name",
            MaxLength = SafePath.MaxNameChars,
            Height = 40,
            MinHeight = 40,
            CornerRadius = new CornerRadius(12),
            Padding = new Thickness(12, 0, 12, 0),
            VerticalContentAlignment = VerticalAlignment.Center,
            HorizontalAlignment = HorizontalAlignment.Stretch
        };
        var errorText = new TextBlock
        {
            FontSize = 13,
            LineHeight = 19,
            Foreground = Res("DangerBrush"),
            TextWrapping = TextWrapping.Wrap,
            Visibility = Visibility.Collapsed
        };
        var content = new StackPanel { Spacing = 10 };
        if (!string.IsNullOrWhiteSpace(note))
        {
            content.Children.Add(new TextBlock
            {
                Text = note,
                FontSize = 13,
                LineHeight = 19,
                Foreground = Res("MutedBrush"),
                TextWrapping = TextWrapping.Wrap
            });
        }
        content.Children.Add(nameBox);
        content.Children.Add(errorText);

        var dialog = new ContentDialog
        {
            Title = title,
            Content = content,
            PrimaryButtonText = primaryText,
            CloseButtonText = "Cancel",
            DefaultButton = ContentDialogButton.Primary,
            XamlRoot = xamlRoot
        };
        string? chosen = null;
        dialog.PrimaryButtonClick += (_, args) =>
        {
            var err = LightingProfileDocument.ValidateName(
                nameBox.Text, out var validName);
            if (err is not null)
            {
                errorText.Text = err;
                errorText.Visibility = Visibility.Visible;
                args.Cancel = true;
                return;
            }
            chosen = validName;
        };
        var result = await dialog.ShowAsync();
        return result == ContentDialogResult.Primary ? chosen : null;
    }

    public static async Task<(bool Ok, string Message)> ImportProfileDialogAsync(
        XamlRoot xamlRoot)
    {
        if (MainWindow.Instance is null)
            return (false, "Window is not ready to open a file picker.");
        var picker = new Windows.Storage.Pickers.FileOpenPicker();
        picker.FileTypeFilter.Add(".json");
        WinRT.Interop.InitializeWithWindow.Initialize(
            picker, WinRT.Interop.WindowNative.GetWindowHandle(MainWindow.Instance));
        var file = await picker.PickSingleFileAsync();
        if (file is null)
            return (false, "");

        var props = await file.GetBasicPropertiesAsync();
        if (props.Size == 0 || props.Size > PersistenceSchema.MaxDocumentBytes)
            return (false, "That profile file is empty or oversize, so nothing was imported.");

        var json = await Windows.Storage.FileIO.ReadTextAsync(file);
        var err = ProfileDocumentStore.Import(json, overwriteConfirmed: false);
        if (err is not null &&
            err.Contains("Confirm overwrite", StringComparison.Ordinal))
        {
            var confirm = new ContentDialog
            {
                Title = "Overwrite local profile?",
                Content = "A local profile with that name already exists. Replace it with the imported look?",
                PrimaryButtonText = "Overwrite",
                CloseButtonText = "Cancel",
                DefaultButton = ContentDialogButton.Close,
                XamlRoot = xamlRoot
            };
            if (await confirm.ShowAsync() != ContentDialogResult.Primary)
                return (false, "Import cancelled; existing profile was not overwritten.");
            err = ProfileDocumentStore.Import(json, overwriteConfirmed: true);
        }
        return err is null
            ? (true, "Imported local profile look. No hardware command was sent.")
            : (false, err);
    }

    public static async Task<(bool Ok, string Message)> ExportProfileDialogAsync(
        XamlRoot xamlRoot, string name)
    {
        if (MainWindow.Instance is null)
            return (false, "Window is not ready to open a file picker.");
        var json = ProfileDocumentStore.Export(name, out var exportError);
        if (json is null)
            return (false, exportError ?? "That profile has no local look document to export.");

        var picker = new Windows.Storage.Pickers.FileSavePicker
        {
            SuggestedFileName = SafePath.IsSafeName(name)
                ? name.Trim()
                : "nrgb-profile"
        };
        picker.FileTypeChoices.Add("NRGB Profile JSON", new List<string> { ".json" });
        WinRT.Interop.InitializeWithWindow.Initialize(
            picker, WinRT.Interop.WindowNative.GetWindowHandle(MainWindow.Instance));
        var file = await picker.PickSaveFileAsync();
        if (file is null)
            return (false, "");

        await Windows.Storage.FileIO.WriteTextAsync(file, json);
        return (true, $"Exported local profile '{name}' to JSON.");
    }

}
