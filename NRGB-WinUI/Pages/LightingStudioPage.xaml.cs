using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Shapes;
using NrgbWinUI.Controls;
using NrgbWinUI.Models;
using NrgbWinUI.Services;
using Windows.Foundation;
using Windows.System;
using Windows.UI;
using Windows.UI.ViewManagement;
using System.Numerics;

namespace NrgbWinUI.Pages;

/// <summary>
/// Lighting Studio: live preview above the single Studio card
/// (tabs, effect, colour/gradient, brightness/speed, nested
/// Advanced Colour Engine, Apply). Lighting only: no device, zone
/// or sync selection here; Apply targets the zones selected on Home
/// through AppController.ApplyAsync(), and the result shown is only
/// what the Neuro Engine confirmed (LastApplyMessage / Banner).
/// Every slider writes App.State and notifies, so the sidebar and
/// Home LED previews follow the same values immediately.
/// </summary>
public sealed partial class LightingStudioPage : Page
{
    // Favourites/history: Services/ColourStore owns the
    // atomic, schema-versioned, corrupt-safe persistence. A
    // blocked store keeps its original file untouched and the
    // reason is shown in the message area.
    private readonly ColourStore _store;
    private bool _syncing = true;
    private bool _suppressSync;
    private bool _subscribed;
    private string? _dismissedMessage;
    private bool _hexFocused;
    private EffectId? _effectShown;
    private TextBox? _numericFocused;
    private bool _applyBusy;
    private double? _pinnedScrollOffset;
    private Microsoft.UI.Dispatching.DispatcherQueueTimer?
        _scrollPinTimer;
    private string? _swatchSignature;
    private string? _favouritesSignature;
    private string? _historySignature;
    private bool _favouritesShown;
    private bool _historyShown;
    private readonly DraftHistory _draftHistory = new();
    private DraftSnapshot? _sliderDragSnapshot;
    private bool _swatchesDirty;
    private Microsoft.UI.Dispatching.DispatcherQueueTimer? _sliderCommitTimer;
    private string? _colourFeedback;

    public LightingStudioPage()
    {
        _store = ColourStore.Load();
        InitializeComponent();
        // Apply scroll pin (see Apply_Click).
        StudioScroll.ViewChanged += (_, _) => RestorePinnedScroll();
        StudioScroll.LayoutUpdated += (_, _) => RestorePinnedScroll();
        foreach (var sl in new[] { BrightnessSlider, SpeedSlider, SaturationSlider, LightnessSlider, GammaSlider, RedGainSlider, GreenGainSlider, BlueGainSlider })
            AttachSliderDragGuard(sl);
        BuildEffectSelector();
        WireEffectButtonChrome();
        foreach (var box in new[]
                 {
                     NumR, NumG, NumB, NumHsvH, NumHsvS, NumHsvV,
                     NumHslH, NumHslS, NumHslL,
                     NumOklchL, NumOklchC, NumOklchH
                 })
            box.GotFocus += (sender, _) =>
                _numericFocused = sender as TextBox;
        Loaded += Page_Loaded;
        Unloaded += Page_Unloaded;
        SyncFromState();
    }

    private void Page_Loaded(object sender, RoutedEventArgs e)
    {
        if (!_subscribed)
        {
            AppController.StateChanged += OnStateChanged;
            _subscribed = true;
        }
        SyncFromState();
    }

    private void Page_Unloaded(object sender, RoutedEventArgs e)
    {
        // No storyboard outlives the page: the forever pulse
        // stops here, panels settle visible.
        FlushPendingSliderHistory();
        foreach (var panel in new UIElement[]
                 { EffectPanel, ColourPanel,
                   GeneratedNote, SpeedPanel })
            panel.Opacity = 1;
        if (!_subscribed) return;
        AppController.StateChanged -= OnStateChanged;
        _subscribed = false;
    }

    private void OnStateChanged()
    {
        if (_suppressSync || _draggingSliders.Count > 0) return;
        if (DispatcherQueue.HasThreadAccess)
            SyncFromState();
        else
            DispatcherQueue.TryEnqueue(() =>
            {
                if (!_suppressSync) SyncFromState();
            });
    }

    /// <summary>Notify other listeners without re-syncing ourselves:
    /// the local handler has already updated this page, and rebuilding
    /// panels mid-drag or mid-click would disturb the control in use.</summary>
    private void NotifyLocalCoalesced()
    {
        PageHelpers.NoteDraftEdited();
        AppController.NotifyCoalesced();
    }

    private void NotifyLocal()
    {
        // Every Studio draft edit funnels through here; recording
        // it blocks Synced capture if an apply is in flight.
        PageHelpers.NoteDraftEdited();
        _suppressSync = true;
        try { AppController.Notify(); }
        finally { _suppressSync = false; }
    }

    private void FlushPendingSliderHistory()
    {
        _sliderCommitTimer?.Stop();
        if (_sliderDragSnapshot is { } pending)
        {
            _sliderDragSnapshot = null;
            if (!pending.SameAs(DraftSnapshot.FromState(App.State)))
                _draftHistory.Push(pending);
        }
    }

    private void RecordUndoSnapshot(DraftSnapshot before)
    {
        FlushPendingSliderHistory();
        if (!before.SameAs(DraftSnapshot.FromState(App.State)))
            _draftHistory.Push(before);
    }

    private void SetColourFeedback(string? message)
    {
        _colourFeedback = string.IsNullOrWhiteSpace(message) ? null : message;
        ColourFeedbackText.Text = _colourFeedback ?? "";
        ColourFeedbackText.Visibility = _colourFeedback is null
            ? Visibility.Collapsed
            : Visibility.Visible;
    }

    private void Undo_Click(object sender, RoutedEventArgs e)
    {
        FlushPendingSliderHistory();
        var target = _draftHistory.Undo(DraftSnapshot.FromState(App.State));
        if (target is null || !target.TryRestoreTo(App.State, out _)) return;
        SetColourFeedback(null);
        SyncFromState();
        NotifyLocal();
    }

    private void Redo_Click(object sender, RoutedEventArgs e)
    {
        FlushPendingSliderHistory();
        var target = _draftHistory.Redo(DraftSnapshot.FromState(App.State));
        if (target is null || !target.TryRestoreTo(App.State, out _)) return;
        SetColourFeedback(null);
        SyncFromState();
        NotifyLocal();
    }

    // ------------------------------------------------------------ sync

    private void SyncFromState()
    {
        _syncing = true;
        try
        {
            var s = App.State;
            // Draft is shown exactly as it is: no silent clamping
            // or colour rewriting here. An out-of-range draft
            // disables Apply with the reason, so the preview can
            // never differ from the payload that would be sent.
            var draftError = EffectRegistry.DraftError(s);

            // Live preview card: caption truth is the draft effect
            // plus Paused / Synced / N selected / No device selected.
            _ = RustCoreBridge.TryPreviewRgbEffectJson(
                EffectRegistry.Definition(s.Effect).BackendName,
                139, 92, 246,
                (byte)Math.Clamp(s.Brightness, 0, 100),
                (byte)Math.Clamp(s.Speed, 1, 100),
                (int)s.Direction,
                0, 16, out var rgbBackend);
            ZonesText.Text = s.Selected.Count == 0
                ? "Zones: none selected. Select a device on Home or " +
                  "on Home; preview changes are not sent until Apply."
                : $"Zones: {string.Join(", ", s.Selected.Select(PageHelpers.ZoneDisplayName))} " +
                  "(preview only until Apply is confirmed)";
            var extendedCatalog = ExtendedEffectCatalog.BuildCatalog(s.Detect);
            var extendedSupported = extendedCatalog.Count(e => e.SupportedByEngine);
            CapabilityText.Text =
                $"{AppState.EffectLabel(s.Effect)}: " +
                s.Capability(s.Effect).StatusLabel +
                $" · Direction: {s.Direction} · Engine catalog: {extendedSupported}/{extendedCatalog.Count} supported";

            // Visibility matrix: swatches only for the
            // picked-colour effects; Rainbow / Spectrum explain
            // themselves; speed is hidden on Static.
            ColourPanel.Visibility = s.ShowSwatches
                ? Visibility.Visible : Visibility.Collapsed;
            GeneratedNote.Visibility = s.GeneratesOwnColours
                ? Visibility.Visible : Visibility.Collapsed;
            SpeedPanel.Visibility = s.ShowSpeed
                ? Visibility.Visible : Visibility.Collapsed;
            // Effects the engine does not offer stay selectable for
            // preview (dimmed, plain label); Apply is disabled for
            // them and they are never sent under a guessed name.
            if (_effectCapabilitySignature != string.Join(",",
                    s.Detect?.Effects ?? new List<string>()) ||
                _effectShown != s.Effect)
                BuildEffectSelector();

            SetSliderIfIdle(BrightnessSlider, s.Brightness);
            SetSliderIfIdle(SpeedSlider, s.Speed);
            SetSliderIfIdle(SaturationSlider, s.ColourSaturation);
            SetSliderIfIdle(LightnessSlider, s.ColourLightness);
            SetSliderIfIdle(GammaSlider, s.Gamma);
            SetSliderIfIdle(RedGainSlider, s.RedGain);
            SetSliderIfIdle(GreenGainSlider, s.GreenGain);
            SetSliderIfIdle(BlueGainSlider, s.BlueGain);

            // Apply is disabled while lighting is not confirmed
            // on, while an apply is running, or with zero
            // controllable zones selected — always with the
            // reason on the button. Preview-only effects stay
            // selectable for preview but Apply is disabled from
            // backend capability, never a silent substitution.
            var previewOnly = s.CurrentCapability.PreviewOnly;
            var applyReason = PageHelpers.ApplyDisabledReason();
            // Applied / Apply to device (Dawood, 2026-12-17),
            // same rule as Home Quick lighting: "Applied"
            // disabled+grey only while this exact selection is
            // confirmed; any change re-enables
            // "Apply to device"; failure never reads "Applied".
            var presentation = PageHelpers.ApplyPresentation(
                applyReason ?? (previewOnly
                    ? "Preview only \u2014 not offered by the Neuro Engine"
                    : draftError));
            if (_applyBusy || s.Applying)
            {
                ApplyButton.IsEnabled = true;
                QuickApplyButton.IsEnabled = true;
                ApplyButton.Opacity = 0.72;
                QuickApplyButton.Opacity = 0.72;
                ApplyButton.Background =
                    PageHelpers.ApplyButtonBackground(false);
                QuickApplyButton.Background =
                    PageHelpers.ApplyButtonBackground(false);
                ApplyLabel.Text = "Applying\u2026";
                QuickApplyLabel.Text = "Applying\u2026";
            }
            else
            {
                ApplyButton.Opacity = 1.0;
                QuickApplyButton.Opacity = 1.0;
                if (!presentation.IsEnabled &&
                    (ApplyButton.FocusState != FocusState.Unfocused ||
                     QuickApplyButton.FocusState != FocusState.Unfocused))
                {
                    var offset = _pinnedScrollOffset ?? StudioScroll.VerticalOffset;
                    _pinnedScrollOffset = offset;
                    if (ApplyButton.FocusState != FocusState.Unfocused)
                        ApplyFocusSink.Focus(FocusState.Programmatic);
                    else if (QuickApplyButton.FocusState != FocusState.Unfocused)
                        QuickApplyFocusSink.Focus(FocusState.Programmatic);
                    DispatcherQueue.TryEnqueue(() =>
                        StudioScroll.ChangeView(null, offset, null, true));
                    ReleaseScrollPinSoon();
                }
                ApplyButton.IsEnabled = presentation.IsEnabled;
                QuickApplyButton.IsEnabled = presentation.IsEnabled;
                ApplyButton.Background =
                    PageHelpers.ApplyButtonBackground(
                        presentation.IsApplied);
                QuickApplyButton.Background =
                    PageHelpers.ApplyButtonBackground(
                        presentation.IsApplied);
                ApplyLabel.Text = presentation.Label;
                QuickApplyLabel.Text = presentation.Label;
            }
            ToolTipService.SetToolTip(ApplyButton,
                presentation.IsApplied
                    ? "This selection is already applied to the device."
                    : applyReason ?? draftError ??
                          (previewOnly
                              ? "Preview only \u2014 the Neuro Engine does " +
                                "not offer this effect on this hardware."
                              : "Apply the current selection to the device."));
            ToolTipService.SetToolTip(QuickApplyButton,
                presentation.IsApplied
                    ? "This selection is already applied to the device."
                    : "Apply the current selection to the device");

            UndoButton.IsEnabled = _draftHistory.CanUndo;
            RedoButton.IsEnabled = _draftHistory.CanRedo;
            ColourFeedbackText.Text = _colourFeedback ?? "";
            ColourFeedbackText.Visibility = _colourFeedback is null
                ? Visibility.Collapsed : Visibility.Visible;
            if (!_hexFocused) HexBox.Text = EffectiveHexDisplay();

            // Rebuilds are signature-guarded: SyncFromState runs on
            // every external notify, and clearing/rebuilding rows
            // each time flickers, drops hover state and orphans an
            // open picker flyout.
            var engineSignature = string.Join("|",
                s.ExactColourMode, s.ColourSaturation, s.ColourLightness,
                s.Gamma, s.RedGain, s.GreenGain, s.BlueGain);
            if (engineSignature != _swatchSignature)
            {
                _swatchSignature = engineSignature;
                BuildSwatches();
            }
            else
            {
                PageHelpers.SyncSelectionRing(
                    SwatchPanel, SwatchRingCanvas);
                SwatchHexText.Text =
                    EffectRegistry.IsValidColour(s.Color)
                        ? ToHex(EffectiveColour(s))
                        : "Invalid colour";
            }
            var favouritesSignature = s.Color + "|" +
                string.Join(",", _store.Favourites);
            if (favouritesSignature != _favouritesSignature)
            {
                _favouritesSignature = favouritesSignature;
                _favouritesShown = BuildColourRows(
                    FavouritesPanel, _store.Favourites,
                    hex => PickBaseColour(hex, remember: false));
            }
            FavouritesSection.Visibility = _favouritesShown
                ? Visibility.Visible : Visibility.Collapsed;
            var historySignature = s.Color + "|" +
                string.Join(",", _store.History);
            if (historySignature != _historySignature)
            {
                _historySignature = historySignature;
                _historyShown = BuildColourRows(
                    HistoryPanel, _store.History,
                    hex => PickBaseColour(hex, remember: false));
            }
            HistorySection.Visibility = _historyShown
                ? Visibility.Visible : Visibility.Collapsed;
            UpdateLabels();
            UpdateReadout();
            UpdateSaturationChips();
            UpdateMessage();
        }
        finally
        {
            _syncing = false;
        }
    }

    /// <summary>
    /// Synced only when the whole draft — every colour-engine
    /// value included — still
    /// matches the draft the engine last confirmed, wherever that
    /// apply was pressed (PageHelpers confirmed signature). The
    /// old page-local applied-stops memory went stale on
    /// Home/Sync/profile applies and died on navigation.
    /// </summary>
    private static bool IsSynced(AppState s) =>
        PageHelpers.IsPreviewSynced();

    /// <summary>Activity icon pulses only while lighting is on.</summary>
    private static bool AnimationsEnabled()
    {
        try { return new UISettings().AnimationsEnabled; }
        catch { return true; }
    }

    /// <summary>
    /// Effect selector (Electron effect-select): the button shows a
    /// 20px dot (smooth conic rainbow disc for Rainbow / Spectrum,
    /// the exact Electron gradients for Aurora / Plasma / Fire /
    /// Ocean, solid purple for picked-
    /// colour effects), the plain label and a chevron that rotates
    /// while the list is open. List rows are h40 with a selected
    /// check; an effect the engine does not offer is dimmed to
    /// 40% opacity with a plain label and stays selectable for
    /// preview — Apply is disabled for it, never substituted.
    /// </summary>
    private string? _effectCapabilitySignature;

    private void BuildEffectSelector()
    {
        var s = App.State;
        _effectCapabilitySignature = string.Join(",",
            s.Detect?.Effects ?? new List<string>());
        _effectShown = s.Effect;
        EffectDotHost.Children.Clear();
        EffectDotHost.Children.Add(EffectDot(s.Effect));
        EffectLabelText.Text = AppState.EffectLabel(s.Effect);

        EffectListPanel.Children.Clear();
        foreach (var id in EffectRegistry.All.Select(d => d.Id))
        {
            var previewOnly = s.Capability(id).PreviewOnly;
            var selected = id == s.Effect;
            var grid = new Grid { ColumnSpacing = 12 };
            grid.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(1, GridUnitType.Star) });
            grid.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(92) });
            grid.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(24) });
            var label = new TextBlock
            {
                Text = AppState.EffectLabel(id),
                FontSize = 14,
                MaxLines = 1,
                TextTrimming = TextTrimming.CharacterEllipsis,
                Foreground = Res(selected && !previewOnly
                    ? "TextBrush" : "MutedBrush"),
                VerticalAlignment = VerticalAlignment.Center
            };
            Grid.SetColumn(label, 0);
            grid.Children.Add(label);
            if (previewOnly)
            {
                var note = new TextBlock
                {
                    Text = "Preview only",
                    FontSize = 11,
                    Foreground = Res("MutedBrush"),
                    HorizontalAlignment = HorizontalAlignment.Right,
                    TextAlignment = TextAlignment.Right,
                    VerticalAlignment = VerticalAlignment.Center
                };
                // Fixed right column before the selected check;
                // plain visible label, not colour/opacity alone.
                Grid.SetColumn(note, 1);
                grid.Children.Add(note);
            }
            if (selected)
            {
                var check = PageHelpers.Icon(
                    PageHelpers.CheckIcon, 16, Res("PrimaryBrush"), 2);
                check.HorizontalAlignment = HorizontalAlignment.Center;
                check.VerticalAlignment = VerticalAlignment.Center;
                Grid.SetColumn(check, 2);
                grid.Children.Add(check);
            }
            var row = new Button
            {
                Height = 40,
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12, 0, 12, 0),
                VerticalContentAlignment = VerticalAlignment.Center,
                Background = new SolidColorBrush(
                    Microsoft.UI.Colors.Transparent),
                BorderBrush = new SolidColorBrush(
                    Microsoft.UI.Colors.Transparent),
                BorderThickness = new Thickness(1),
                HorizontalAlignment = HorizontalAlignment.Stretch,
                HorizontalContentAlignment = HorizontalAlignment.Stretch,
                Opacity = previewOnly ? 0.40 : 1,
                Content = grid,
                Tag = id
            };
            AutomationProperties.SetName(row, previewOnly
                ? $"{AppState.EffectLabel(id)}, preview only, " +
                  "not offered by the Neuro Engine"
                : AppState.EffectLabel(id));
            if (previewOnly)
                ToolTipService.SetToolTip(row,
                    "Not offered by the Neuro Engine");
            WireHoverChrome(row);
            row.Click += (_, _) =>
            {
                var before = DraftSnapshot.FromState(App.State);
                // Immediate draft selection (Dawood 2026-12-16):
                // label, dot, options panels, preview and Apply
                // state follow the picked effect at once; only
                // the hardware waits for Apply.
                App.State.Effect = id;
                RecordUndoSnapshot(before);
                EffectFlyout.Hide();
                EffectLabelText.Text = AppState.EffectLabel(id);
                EffectDotHost.Children.Clear();
                EffectDotHost.Children.Add(EffectDot(id));
                SyncFromState();
                NotifyLocal();
            };
            EffectListPanel.Children.Add(row);
        }
    }

    private static FrameworkElement EffectDot(EffectId id)
    {
        if (id is EffectId.RainbowWave or EffectId.SpectrumCycle)
            return RainbowDisc(20);
        var ellipse = new Ellipse { Width = 20, Height = 20 };
        ellipse.Fill = id switch
        {
            EffectId.Aurora => GradientBrush(
                new[] { "#0a7a5c", "#19d68f", "#8a3ffc" }),
            EffectId.Plasma => GradientBrush(
                new[] { "#6a1fd0", "#12c8d8", "#ff4fa3" }),
            EffectId.Fire => GradientBrush(
                new[] { "#a81e00", "#e85d04", "#faa307" }),
            EffectId.Ocean => GradientBrush(
                new[] { "#043a7a", "#0aa6c2", "#3fd9c0" }),
            EffectId.AuroraDrift => GradientBrush(
                new[] { "#00d47e", "#00b8a9", "#1f7ae0", "#8a4fff" }),
            EffectId.MeteorRain => GradientBrush(
                new[] { "#060d24", "#1b5ea8", "#3ac8ff", "#e8f9ff" }),
            EffectId.OceanPulse => GradientBrush(
                new[] { "#044a9c", "#087ec4", "#2ad6c0" }),
            EffectId.Nebula => GradientBrush(
                new[] { "#2a1052", "#a855f7", "#ec4899" }),
            EffectId.CometTail => GradientBrush(
                new[] { "#080a18", "#7c3aed", "#f0f9ff" }),
            EffectId.EmberGlow => GradientBrush(
                new[] { "#5c1000", "#e04800", "#ffb347" }),
            EffectId.CrystalRain => GradientBrush(
                new[] { "#061126", "#7dd3fc", "#e0f7ff" }),
            EffectId.SolarFlare => GradientBrush(
                new[] { "#8f2500", "#ff9100", "#fff59d" }),
            EffectId.ForestMist => GradientBrush(
                new[] { "#0d4a2e", "#3db876", "#7ae0a0" }),
            EffectId.VelvetNight => GradientBrush(
                new[] { "#07061a", "#2a1d6e", "#1e3a8a" }),
            _ => new SolidColorBrush(ParseHex("#a020f0"))
        };
        return ellipse;
    }

    /// <summary>Subtle purple hover / pressed / focus chrome,
    /// instant so reduced motion is honoured by construction.</summary>
    private void WireHoverChrome(Button button)
    {
        button.PointerEntered += (_, _) =>
            button.Background = Res("AccentBrush");
        button.PointerExited += (_, _) => button.Background =
            new SolidColorBrush(Microsoft.UI.Colors.Transparent);
        button.PointerPressed += (_, _) =>
            button.Background = Res("SecondaryBrush");
        button.GotFocus += (_, _) =>
            button.BorderBrush = Res("PrimaryBrush");
        button.LostFocus += (_, _) => button.BorderBrush =
            new SolidColorBrush(Microsoft.UI.Colors.Transparent);
    }

    private void WireEffectButtonChrome()
    {
        EffectButton.PointerEntered += (_, _) =>
            EffectButton.BorderBrush = Res("Primary60Brush");
        EffectButton.PointerExited += (_, _) =>
            EffectButton.BorderBrush = Res("BorderBrush");
        EffectButton.GotFocus += (_, _) =>
            EffectButton.BorderBrush = Res("PrimaryBrush");
        EffectButton.LostFocus += (_, _) =>
            EffectButton.BorderBrush = Res("BorderBrush");
    }

    private void EffectButton_Click(object sender, RoutedEventArgs e)
    {
        // The Flyout attached in XAML opens on click; this handler
        // only sizes the list to the button so rows never clip.
        EffectListPanel.Width =
            Math.Max(320, EffectButton.ActualWidth - 24);
    }

    private void EffectFlyout_Opened(object sender, object e) =>
        RotateChevron(180);

    private void EffectFlyout_Closed(object sender, object e) =>
        RotateChevron(0);

    private void RotateChevron(double angle)
    {
        if (!AnimationsEnabled())
        {
            EffectChevronRotate.Angle = angle;
            return;
        }
        PageHelpers.Animate(EffectChevronRotate, "Angle", angle, 150);
    }

    /// <summary>
    /// Smooth conic rainbow disc: 72 wedges sampled around the hue
    /// circle, the faithful native equivalent of the Electron
    /// conic-gradient rainbow-ring (WinUI has no conic brush).
    /// </summary>
    private static Grid RainbowDisc(double size)
    {
        const int wedges = 72;
        var grid = new Grid { Width = size, Height = size };
        var r = size / 2;
        for (var i = 0; i < wedges; i++)
        {
            var a0 = -Math.PI / 2 + i * Math.PI * 2 / wedges;
            var a1 = a0 + Math.PI * 2 / wedges + 0.01;
            var figure = new PathFigure
            {
                StartPoint = new Point(r, r),
                IsClosed = true
            };
            figure.Segments.Add(new LineSegment
            {
                Point = new Point(r + r * Math.Cos(a0), r + r * Math.Sin(a0))
            });
            figure.Segments.Add(new ArcSegment
            {
                Size = new Size(r, r),
                SweepDirection = SweepDirection.Clockwise,
                Point = new Point(r + r * Math.Cos(a1), r + r * Math.Sin(a1))
            });
            var geometry = new PathGeometry();
            geometry.Figures.Add(figure);
            var colour = ColourEngine.HslToRgb(
                new ColourEngine.Hsl(i * 360.0 / wedges, 1, 0.5));
            grid.Children.Add(new Microsoft.UI.Xaml.Shapes.Path
            {
                Data = geometry,
                Fill = new SolidColorBrush(Color.FromArgb(255,
                    (byte)colour.R, (byte)colour.G, (byte)colour.B))
            });
        }
        return grid;
    }

    /// <summary>
    /// Gradient brush sampled through HSL shorter-hue interpolation,
    /// so the preview bar blends the way the LEDs do.
    /// </summary>
    private static LinearGradientBrush GradientBrush(IReadOnlyList<string> hexStops)
    {
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0, 0),
            EndPoint = new Point(1, 0)
        };
        if (hexStops.Count < 2)
        {
            // Invalid gradient (refused at Apply): preview shows
            // the single stop or nothing, never a fabricated stop.
            var only = hexStops.Count == 1
                ? ParseHex(hexStops[0])
                : Microsoft.UI.Colors.Transparent;
            brush.GradientStops.Add(new GradientStop
                { Color = only, Offset = 0 });
            brush.GradientStops.Add(new GradientStop
                { Color = only, Offset = 1 });
            return brush;
        }
        const int samples = 32;
        for (var i = 0; i <= samples; i++)
        {
            var pos = i / (double)samples * (hexStops.Count - 1);
            var index = Math.Min((int)pos, hexStops.Count - 2);
            var colour = PageHelpers.BlendHslShorterHue(
                ParseHex(hexStops[index]), ParseHex(hexStops[index + 1]),
                pos - index);
            brush.GradientStops.Add(new GradientStop
            {
                Color = colour,
                Offset = i / (double)samples
            });
        }
        return brush;
    }

    private void UpdateLabels()
    {
        var s = App.State;
        BrightnessValue.Text = $"{s.Brightness}%";
        SpeedValue.Text = $"{s.Speed}%";
        SaturationValue.Text = $"{s.ColourSaturation}%";
        LightnessValue.Text = $"{s.ColourLightness}%";
        // Illumination is honestly unavailable: no fake 100%
        // value, no state, and the slider stays disabled.
        IlluminationSlider.Value = 0;
        IlluminationValue.Text = "Not available";
        GammaValue.Text = $"{s.Gamma}%";
        RedGainValue.Text = $"{s.RedGain}%";
        GreenGainValue.Text = $"{s.GreenGain}%";
        BlueGainValue.Text = $"{s.BlueGain}%";
    }

    private void UpdateSaturationChips()
    {
        var s = App.State;
        foreach (var (button, value) in new[]
                 {
                     (SatMutedButton, 30), (SatNaturalButton, 50),
                     (SatVividButton, 75), (SatMaxButton, 100)
                 })
        {
            var active = s.ColourSaturation == value;
            button.BorderBrush = Res(active ? "PrimaryBrush" : "BorderBrush");
            button.Background = active
                ? Res("AccentBrush")
                : new SolidColorBrush(Microsoft.UI.Colors.Transparent);
            button.Foreground = Res(active ? "TextBrush" : "MutedBrush");
        }
    }

    // --------------------------------------------------------- message

    private static string? ComposedMessage()
    {
        var s = App.State;
        if (s.Banner is not null)
            return string.IsNullOrWhiteSpace(s.Banner.Detail)
                ? s.Banner.Title
                : $"{s.Banner.Title} — {s.Banner.Detail}";
        return string.IsNullOrWhiteSpace(s.LastApplyMessage)
            ? null : s.LastApplyMessage;
    }

    private void UpdateMessage()
    {
        var text = _storeError ?? _store.LoadError ?? ComposedMessage();
        if (App.State.Applying || text is null || text == _dismissedMessage)
        {
            MessageBorder.Visibility = Visibility.Collapsed;
            return;
        }
        MessageText.Text = text;
        // The dot follows the result type, never the message text:
        // a banner is a warning, a confirmed apply is success, a
        // refused apply is danger, anything else stays muted.
        MessageDot.Fill = Res(App.State.Banner is not null
            ? "AmberBrush"
            : App.State.LastApplyOk switch
            {
                true => "SuccessBrush",
                false => "DangerBrush",
                null => "MutedBrush"
            });
        MessageBorder.Visibility = Visibility.Visible;
    }

    private void DismissMessage_Click(object sender, RoutedEventArgs e)
    {
        _dismissedMessage = _storeError ?? _store.LoadError ??
                            ComposedMessage();
        MessageBorder.Visibility = Visibility.Collapsed;
    }

    // -------------------------------------------------------- handlers

    private void Slider_Changed(object sender, RangeBaseValueChangedEventArgs e)
    {
        if (_syncing || sender is not Slider slider) return;
        var s = App.State;
        var value = (int)Math.Round(slider.Value);
        // Validated ranges only: an out-of-range slider value is
        // refused, never clamped into a different payload. The
        // disabled Illumination slider has no state and no effect.
        if (value < slider.Minimum || value > slider.Maximum) return;
        _sliderDragSnapshot ??= DraftSnapshot.FromState(s);

        if (slider == BrightnessSlider) s.Brightness = value;
        else if (slider == SpeedSlider) s.Speed = value;
        else if (slider == SaturationSlider) s.ColourSaturation = value;
        else if (slider == LightnessSlider) s.ColourLightness = value;
        else if (slider == GammaSlider) s.Gamma = value;
        else if (slider == RedGainSlider) s.RedGain = value;
        else if (slider == GreenGainSlider) s.GreenGain = value;
        else if (slider == BlueGainSlider) s.BlueGain = value;
        else return;

        // Moving an Advanced colour slider is the explicit
        // opt-in to the transform: exact colour mode turns off
        // and the preview changes at once, visibly. Brightness
        // and speed never touch colour exactness.
        if (slider != BrightnessSlider && slider != SpeedSlider)
            s.ExactColourMode = false;

        UpdateLabels();
        UpdateReadout();
        UpdateSaturationChips();
        // Effective colours follow the colour-engine sliders
        // immediately. Brightness/speed do not change swatch
        // colours, so rebuilding them on every tick only
        // flickered and dropped hover state; the LED preview
        // itself re-reads state every frame either way.
        if (slider != BrightnessSlider && slider != SpeedSlider)
        {
            // Defer swatch rebuild to the commit timer:
            // rebuilding panels on every drag tick caused ghosting
            // and layout shift. Preview re-reads state per frame.
            _swatchSignature = null;
            _swatchesDirty = true;
        }
        if (_sliderCommitTimer is null)
        {
            _sliderCommitTimer = DispatcherQueue.CreateTimer();
            _sliderCommitTimer.Interval = TimeSpan.FromMilliseconds(350);
            _sliderCommitTimer.IsRepeating = false;
            _sliderCommitTimer.Tick += (_, _) =>
            {
                if (_swatchesDirty)
                {
                    _swatchesDirty = false;
                    BuildSwatches();
                }
                FlushPendingSliderHistory();
                UndoButton.IsEnabled = _draftHistory.CanUndo;
                RedoButton.IsEnabled = _draftHistory.CanRedo;
            };
        }
        _sliderCommitTimer.Stop();
        _sliderCommitTimer.Start();
        NotifyLocalCoalesced();
    }

    private void SaturationPreset_Click(object sender, RoutedEventArgs e)
    {
        if (sender is not Button b || b.Tag is not string tag ||
            !int.TryParse(tag, out var value) ||
            value is not (30 or 50 or 75 or 100)) return;
        var before = DraftSnapshot.FromState(App.State);
        App.State.ExactColourMode = false;
        App.State.ColourSaturation = value;
        RecordUndoSnapshot(before);
        SyncFromState();
        NotifyLocal();
    }

    private void Temperature_Click(object sender, RoutedEventArgs e)
    {
        if (sender is not Button b || b.Tag is not string tag) return;
        if (tag is not ("Warm" or "Cool" or "Neutral")) return;
        var s = App.State;
        var before = DraftSnapshot.FromState(s);
        s.ExactColourMode = false;
        (s.RedGain, s.GreenGain, s.BlueGain) = tag switch
        {
            "Warm" => (110, 100, 88),
            "Cool" => (90, 100, 112),
            "Neutral" => (100, 100, 100),
            _ => (s.RedGain, s.GreenGain, s.BlueGain)
        };
        RecordUndoSnapshot(before);
        SyncFromState();
        NotifyLocal();
    }

    /// <summary>
    /// Reset colour resets only the colour engine. The picked base
    /// colour is the user's and is never silently thrown away.
    /// </summary>

    private void ResetColour_Click(object sender, RoutedEventArgs e)
    {
        var s = App.State;
        var before = DraftSnapshot.FromState(s);
        s.HueShift = 0;
        s.ExactColourMode = true;
        s.ColourSaturation = 50;
        s.ColourLightness = 50;
        s.Gamma = 100;
        s.RedGain = 100;
        s.GreenGain = 100;
        s.BlueGain = 100;
        RecordUndoSnapshot(before);
        SetColourFeedback(null);
        SyncFromState();
        NotifyLocal();
    }

    // ----------------------------------------------------- HEX editor

    private void HexBox_GotFocus(object sender, RoutedEventArgs e) =>
        _hexFocused = true;

    private void HexBox_KeyDown(object sender, KeyRoutedEventArgs e)
    {
        if (e.Key != VirtualKey.Enter) return;
        CommitHex();
        e.Handled = true;
    }

    private void HexBox_LostFocus(object sender, RoutedEventArgs e)
    {
        _hexFocused = false;
        CommitHex();
    }

    /// <summary>
    /// The HEX box shows the effective colour (what preview and
    /// Apply use), never the stored base colour.
    /// </summary>
    private static string EffectiveHexDisplay()
    {
        var s = App.State;
        return EffectRegistry.IsValidColour(s.Color)
            ? ColourEngine.ApplyHex(s.Color, s).ToUpperInvariant()
            : s.Color;
    }

    /// <summary>
    /// Commit only a valid 6-digit hex colour; anything else
    /// reverts to the current effective colour, never a guessed
    /// parse. The typed colour is the intended effective colour:
    /// the stored base is its inverse under the current
    /// colour-engine settings, exactly like the picker, so the
    /// sliders are not silently reset.
    /// </summary>
    private void CommitHex()
    {
        if (!ColourInput.TryParseHex(HexBox.Text, out var parsed, out var hexError))
        {
            HexBox.Text = EffectiveHexDisplay();
            SetColourFeedback(hexError);
            return;
        }
        var normalised = "#" + parsed[1..].ToLowerInvariant();
        if (string.Equals(normalised, EffectiveHexDisplay(),
                StringComparison.OrdinalIgnoreCase))
        {
            HexBox.Text = EffectiveHexDisplay();
            SetColourFeedback(null);
            return;
        }
        var actual = PickEffectiveColour(normalised);
        HexBox.Text = EffectiveHexDisplay();
        NoteExactColourResult(normalised, actual);
    }

    /// <summary>
    /// Honest gamut feedback: some exact colours cannot be
    /// reproduced under a non-neutral colour-engine transform
    /// (no base colour maps to them). Say so and name the closest
    /// effective colour preview/Apply will use, instead of
    /// pretending the typed colour was achieved.
    /// </summary>
    private void NoteExactColourResult(string intended, string? actual)
    {
        if (actual is not null && !string.Equals(intended, actual,
                StringComparison.OrdinalIgnoreCase))
            SetColourFeedback(
                $"Exact {intended.ToUpperInvariant()} cannot be " +
                "reproduced with the current colour-engine " +
                $"settings; closest effective colour is " +
                $"{actual.ToUpperInvariant()}. Preview and Apply " +
                "use that colour. Neutral hue/lightness gives " +
                "the exact colour.");
        else
            SetColourFeedback(null);
    }

    private void RestorePinnedScroll()
    {
        if (_pinnedScrollOffset is double offset)
        {
            var max = StudioScroll.ScrollableHeight;
            var target = max > 0 ? Math.Clamp(offset, 0, max) : offset;
            if (Math.Abs(StudioScroll.VerticalOffset - target) > 0.5)
                StudioScroll.ChangeView(null, target, null, true);
        }
    }

    private void ReleaseScrollPinSoon()
    {
        _scrollPinTimer ??= DispatcherQueue.CreateTimer();
        _scrollPinTimer.Stop();
        _scrollPinTimer.Interval = TimeSpan.FromMilliseconds(700);
        _scrollPinTimer.IsRepeating = false;
        _scrollPinTimer.Tick -= ScrollPinTimer_Tick;
        _scrollPinTimer.Tick += ScrollPinTimer_Tick;
        _scrollPinTimer.Start();
    }

    private void ScrollPinTimer_Tick(
        Microsoft.UI.Dispatching.DispatcherQueueTimer sender,
        object args)
    {
        RestorePinnedScroll();
        _pinnedScrollOffset = null;
    }

    private async void Apply_Click(object sender, RoutedEventArgs e)
    {
        if (_applyBusy) return;
        _applyBusy = true;
        // Same rule as Home (Dawood, 2026-12-17): Apply must
        // not send the page back to the top. Disabling the
        // focused button moved focus up and the scroller
        // followed; keep focus here and restore the offset.
        // Same root cause and fix as Home: the ScrollViewer
        // is not keyboard-focusable, so Focus() never moved
        // focus off the Apply button and disabling it sent
        // the page to the top. Pin the offset instead.
        var clickedButton = sender as Button;
        var hadApplyFocus = ApplyButton.FocusState != FocusState.Unfocused;
        var hadQuickFocus = QuickApplyButton.FocusState != FocusState.Unfocused;
        _pinnedScrollOffset = StudioScroll.VerticalOffset;
        var scrollOffset = _pinnedScrollOffset.Value;
        ApplyButton.Opacity = 0.72;
        QuickApplyButton.Opacity = 0.72;
        ApplyLabel.Text = "Applying\u2026";
        QuickApplyLabel.Text = "Applying\u2026";
        _dismissedMessage = null;
        // Preview and Apply stay separate: only this click sends,
        // and the outcome type (including partial, where only
        // appliedChannels count) is recorded by the controller /
        // queue from the engine answer. Never re-derive success
        // here from "no banner + a snapshot exists".
        try { await PageHelpers.QueueApplyAsync(); }
        finally
        {
            _applyBusy = false;
            SyncFromState();
            if (hadApplyFocus && ApplyButton.IsEnabled)
                ApplyButton.Focus(FocusState.Programmatic);
            else if (hadQuickFocus && QuickApplyButton.IsEnabled)
                QuickApplyButton.Focus(FocusState.Programmatic);
            else if (clickedButton is not null && clickedButton.IsEnabled &&
                     (hadApplyFocus || hadQuickFocus))
                clickedButton.Focus(FocusState.Programmatic);
            DispatcherQueue.TryEnqueue(() =>
                StudioScroll.ChangeView(null, scrollOffset, null, true));
            ReleaseScrollPinSoon();
        }
    }

    // --------------------------------------------------- colour picking

    private void PickBaseColour(string hex, bool remember = true)
    {
        var normalised = NormalizeHex(hex);
        if (normalised is null) return;
        var before = DraftSnapshot.FromState(App.State);
        // Picking a colour is exact.
        App.State.ExactColourMode = true;
        App.State.Color = normalised;
        PageHelpers.NoteDraftEdited();
        RecordUndoSnapshot(before);
        // Design/history/favourite clicks are selection only:
        // they never reorder or recolour the swatch rows.
        if (remember)
        {
            _store.Remember(normalised);
            SaveStore();
        }
        SyncFromState();
        NotifyLocal();
    }

    /// <summary>
    /// Pick a user-facing exact/effective colour (HEX entry or a
    /// design swatch): store the inverse base colour under the
    /// current colour-engine settings, like the picker, without
    /// resetting any slider. Returns the actual effective colour
    /// achieved, which differs only when the intended colour is
    /// outside the transform's gamut.
    /// </summary>
    private string? PickEffectiveColour(string hex, bool remember = true)
    {
        var normalised = NormalizeHex(hex);
        if (normalised is null) return null;
        // Exact colour: the picked hex itself is stored, so
        // preview and
        // payload carry it byte for byte. No inverse-base or
        // gamut approximation is needed any more.
        PickBaseColour(normalised, remember);
        return normalised;
    }

    /// <summary>
    /// Favourite toggle on the base colour (Electron
    /// toggleFavourite): adds lighting.color when absent, removes
    /// it when present. The heart fills while the base colour is
    /// a favourite. Picking a favourite sets the base colour only;
    /// the colour engine is left exactly as the user set it.
    /// </summary>
    private void FavouriteToggle_Click(object sender, RoutedEventArgs e)
    {
        var colour = NormalizeHex(App.State.Color);
        if (colour is null) return;
        _store.ToggleFavourite(colour);
        SaveStore();
        SyncFromState();
    }

    private void UpdateFavouriteHeart()
    {
        var isFavourite = _store.IsFavourite(App.State.Color);
        FavouriteHeart.Fill = isFavourite
            ? Res("WhiteBrush")
            : new SolidColorBrush(Microsoft.UI.Colors.Transparent);
        FavouriteHeart.Stroke = Res("WhiteBrush");
    }

    // ------------------------------------------------------ swatches

    /// <summary>
    /// The eight calibrated swatches at pitch 44 (32px disc, offset
    /// ring, wrap grid), shown in their exact design colour, plus
    /// the dashed custom picker and the mono hex readout. Picking
    /// one stores the inverse base colour so preview/Apply aim at
    /// that exact colour without resetting the sliders.
    /// </summary>
    private void BuildSwatches()
    {
        SwatchPanel.Children.Clear();
        var s = App.State;
        FrameworkElement? selectedCell = null;
        for (var i = 0; i < AppState.Swatches.Length; i++)
        {
            var hex = AppState.Swatches[i];
            // Selection follows the draft colour on click; the
            // white ring is the sliding overlay, not a per-cell
            // ring that jumps.
            Grid? cellRef = null;
            var cell = MakeSwatch(hex, 32,
                false,
                () =>
                {
                    // Park focus on a safe non-editable control in the same
                    // viewport before notifying/refreshing.
                    EffectButton.Focus(FocusState.Programmatic);
                    // White circle to the clicked colour at once,
                    // before Apply and before the panel rebuild.
                    if (cellRef is not null)
                        PageHelpers.MoveSelectionRing(
                            SwatchRingCanvas, cellRef);
                    var actual = PickEffectiveColour(hex, remember: false);
                    NoteExactColourResult(hex, actual);
                },
                null);
            cellRef = cell;
            cell.Tag = hex;
            if (string.Equals(
                    ColourEngine.ApplyHex(s.Color, s), hex,
                    StringComparison.OrdinalIgnoreCase))
                selectedCell = cell;
            SwatchPanel.Children.Add(cell);
        }
        SwatchPanel.Children.Add(MakeCustomSwatch());
        PageHelpers.MoveSelectionRing(SwatchRingCanvas, selectedCell, animate: false);
        SwatchHexText.Text = EffectRegistry.IsValidColour(s.Color)
            ? ToHex(EffectiveColour(s))
            : "Invalid colour";
    }

    /// <summary>Dashed custom-colour picker; filled with the
    /// effective colour when the picked colour is not a swatch.</summary>
    private Grid MakeCustomSwatch()
    {
        var s = App.State;
        var isSwatch = AppState.Swatches.Any(hex =>
            string.Equals(ColourEngine.ApplyHex(s.Color, s), hex,
                StringComparison.OrdinalIgnoreCase));
        var scale = new ScaleTransform { ScaleX = 1, ScaleY = 1 };
        var ring = new Ellipse
        {
            Width = 32,
            Height = 32,
            Stroke = Res("MutedBrush"),
            StrokeThickness = 1.5,
            Fill = isSwatch
                ? new SolidColorBrush(Microsoft.UI.Colors.Transparent)
                : new SolidColorBrush(EffectiveColour(s)),
            HorizontalAlignment = HorizontalAlignment.Center,
            VerticalAlignment = VerticalAlignment.Center
        };
        ring.StrokeDashArray = new DoubleCollection { 3, 2 };
        var grid = new Grid
        {
            HorizontalAlignment = HorizontalAlignment.Center,
            VerticalAlignment = VerticalAlignment.Center
        };
        grid.Children.Add(ring);
        grid.Children.Add(PageHelpers.Icon(
            PageHelpers.PlusIcon, 16, Res("MutedBrush"), 2));
        var border = new Grid
        {
            Width = 44,
            Height = 44,
            Background = new SolidColorBrush(Microsoft.UI.Colors.Transparent),
            RenderTransform = scale,
            RenderTransformOrigin = new Point(0.5, 0.5)
        };
        border.Children.Add(grid);

        var picker = new ColorPicker
        {
            Color = EffectiveColour(s),
            IsAlphaEnabled = false,
            IsColorSpectrumVisible = true,
            IsColorPreviewVisible = true,
            IsHexInputVisible = true
        };
        var changed = false;
        DraftSnapshot? flyoutBefore = null;
        picker.ColorChanged += (_, args) =>
        {
            // The picker shows the effective colour beside the
            // swatch; store the base colour that reproduces it.
            if (ToHex(args.NewColor) ==
                ToHex(EffectiveColour(App.State))) return;
            changed = true;
            App.State.ExactColourMode = true;
            App.State.Color = ColourEngine.BaseHexForEffective(
                new RgbColour(args.NewColor.R, args.NewColor.G,
                    args.NewColor.B),
                App.State);
            ring.Fill = new SolidColorBrush(EffectiveColour(App.State));
            SwatchHexText.Text = ToHex(EffectiveColour(App.State));
            if (!_hexFocused) HexBox.Text = EffectiveHexDisplay();
            UpdateReadout();
            NotifyLocal();
        };
        var flyoutContent = new StackPanel { Spacing = 8 };
        flyoutContent.Children.Add(new TextBlock
        {
            Text = "Custom colour",
            FontSize = 13,
            FontWeight = FontWeights.SemiBold,
            Foreground = Res("TextBrush")
        });
        flyoutContent.Children.Add(picker);
        var flyout = new Flyout { Content = flyoutContent, Placement = Microsoft.UI.Xaml.Controls.Primitives.FlyoutPlacementMode.Bottom, FlyoutPresenterStyle = (Style)Application.Current.Resources["NrgbFlyoutPresenterStyle"] };
        flyout.Opened += (_, _) => { flyoutBefore = DraftSnapshot.FromState(App.State); changed = false; };
        flyout.Closed += (_, _) =>
        {
            // Restore focus to a safe non-editable control in the same
            // viewport on every close path (Esc, light-dismiss, toggle).
            DispatcherQueue.TryEnqueue(() =>
                EffectButton.Focus(FocusState.Programmatic));
            if (!changed) return;
            if (flyoutBefore is not null) RecordUndoSnapshot(flyoutBefore);
            _store.Remember(App.State.Color);
            SaveStore();
            SyncFromState();
        };
        border.PointerEntered += (_, _) => AnimateScale(scale, 1.1);
        border.PointerExited += (_, _) => AnimateScale(scale, 1);
        border.PointerPressed += (_, _) => flyout.ShowAt(border);
        return border;
    }

    /// <summary>140ms ease-out hover scale (button-hover spec),
    /// one storyboard for both axes.</summary>
    private static void AnimateScale(ScaleTransform scale, double to)
    {
        if (!AnimationsEnabled())
        {
            scale.ScaleX = to;
            scale.ScaleY = to;
            return;
        }
        var storyboard = new Storyboard();
        foreach (var property in new[] { "ScaleX", "ScaleY" })
        {
            var animation = new DoubleAnimationUsingKeyFrames();
            animation.KeyFrames.Add(new SplineDoubleKeyFrame
            {
                KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(140)),
                Value = to,
                KeySpline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.01, 0), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) }
            });
            Storyboard.SetTarget(animation, scale);
            Storyboard.SetTargetProperty(animation, property);
            storyboard.Children.Add(animation);
        }
        storyboard.Begin();
    }

    /// <summary>History/favourites swatch rows (24px discs at
    /// pitch 32, Electron h-6 w-6 gap-2). Returns false when empty
    /// so the whole section hides, exactly like Electron.</summary>
    private bool BuildColourRows(StackPanel panel, List<string> colours,
        Action<string> onPick)
    {
        panel.Children.Clear();
        if (colours.Count == 0) return false;
        for (var start = 0; start < colours.Count; start += 12)
        {
            var row = new StackPanel
            {
                Orientation = Orientation.Horizontal,
                Spacing = 0
            };
            foreach (var hex in colours.Skip(start).Take(12))
            {
                var picked = hex;
                var current = App.State.Color;
                row.Children.Add(MakeSwatch(
                    picked, 24,
                    string.Equals(current, picked,
                        StringComparison.OrdinalIgnoreCase),
                    () => onPick(picked)));
            }
            panel.Children.Add(row);
        }
        return true;
    }

    private Grid MakeSwatch(string hex, double size, bool selected,
        Action onPick, string? tooltip = null)
    {
        var pitch = size + 12;
        var scale = new ScaleTransform { ScaleX = 1, ScaleY = 1 };
        var cell = new Grid
        {
            Width = pitch,
            Height = pitch,
            Background = new SolidColorBrush(
                Microsoft.UI.Colors.Transparent),
            RenderTransform = scale,
            RenderTransformOrigin = new Point(0.5, 0.5),
            Tag = hex
        };
        cell.Children.Add(new Ellipse
        {
            Width = size,
            Height = size,
            Fill = new SolidColorBrush(ParseHex(hex)),
            HorizontalAlignment = HorizontalAlignment.Center,
            VerticalAlignment = VerticalAlignment.Center
        });
        if (selected)
            cell.Children.Add(new Ellipse
            {
                Width = size + 8,
                Height = size + 8,
                Fill = new SolidColorBrush(
                    Microsoft.UI.Colors.Transparent),
                Stroke = Res("TextBrush"),
                StrokeThickness = 2,
                HorizontalAlignment = HorizontalAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center
            });
        if (tooltip is not null)
            ToolTipService.SetToolTip(cell, tooltip);
        cell.PointerEntered += (_, _) => AnimateScale(scale, 1.1);
        cell.PointerExited += (_, _) => AnimateScale(scale, 1);
        cell.PointerPressed += (_, _) => onPick();
        return cell;
    }

    private void UpdateReadout()
    {
        var c = EffectiveColour(App.State);
        EffectiveSwatch.Fill = new SolidColorBrush(c);
        EffectiveHexText.Text =
            EffectRegistry.IsValidColour(App.State.Color)
                ? $"Effective {ToHex(c)}"
                : "Effective: invalid colour, nothing will be sent";
        UpdateFavouriteHeart();
        if (!ColourEngine.TryHexToRgb(App.State.Color, out _))
        {
            // Numeric editor edits a valid base colour only; an
            // invalid base is shown empty, never as black values.
            foreach (var box in new[]
                     {
                         NumR, NumG, NumB, NumHsvH, NumHsvS, NumHsvV,
                         NumHslH, NumHslS, NumHslL,
                         NumOklchL, NumOklchC, NumOklchH
                     })
                SetNumeric(box, "");
            return;
        }

        var rgb = ColourEngine.HexToRgb(App.State.Color);
        var hsv = ColourEngine.RgbToHsv(rgb);
        var hsl = ColourEngine.RgbToHsl(rgb);
        var oklch = ColourEngine.RgbToOklch(rgb);
        SetNumeric(NumR, $"{(int)Math.Round(rgb.R)}");
        SetNumeric(NumG, $"{(int)Math.Round(rgb.G)}");
        SetNumeric(NumB, $"{(int)Math.Round(rgb.B)}");
        SetNumeric(NumHsvH, $"{Degrees(hsv.H)}");
        SetNumeric(NumHsvS, $"{Percent(hsv.S)}");
        SetNumeric(NumHsvV, $"{Percent(hsv.V)}");
        SetNumeric(NumHslH, $"{Degrees(hsl.H)}");
        SetNumeric(NumHslS, $"{Percent(hsl.S)}");
        SetNumeric(NumHslL, $"{Percent(hsl.L)}");
        SetNumeric(NumOklchL, $"{Percent(oklch.L)}");
        SetNumeric(NumOklchC, FormattableString.Invariant(
            $"{Math.Round(oklch.C, 3):F3}"));
        SetNumeric(NumOklchH, $"{Degrees(oklch.H)}");
    }

    private void SetNumeric(TextBox box, string value)
    {
        if (!ReferenceEquals(_numericFocused, box))
            box.Text = value;
    }

    private void Numeric_KeyDown(object sender, KeyRoutedEventArgs e)
    {
        if (e.Key != VirtualKey.Enter || sender is not TextBox box)
            return;
        CommitNumeric(box);
        e.Handled = true;
    }

    private void Numeric_LostFocus(object sender, RoutedEventArgs e)
    {
        if (sender is not TextBox box) return;
        if (ReferenceEquals(_numericFocused, box))
            _numericFocused = null;
        CommitNumeric(box);
    }

    /// <summary>
    /// Blur/Enter commit, Electron NumberField semantics: a finite
    /// number is clamped into the field range and commits the new
    /// base colour (history recorded by PickBaseColour); anything
    /// else reverts to the current base value. OKLCH commits go
    /// through the exact OKLCH -> RGB inverse.
    /// </summary>
    private void CommitNumeric(TextBox box)
    {
        if (box.Tag is not string field) return;
        // Committing ends the edit: the readout may now overwrite
        // this box, so a clamped (300 -> 255) or reverted value is
        // shown at once instead of the typed text lingering.
        if (ReferenceEquals(_numericFocused, box))
            _numericFocused = null;
        var (min, max) = field switch
        {
            "R" or "G" or "B" => (0.0, 255.0),
            "HsvH" or "HslH" or "OklchH" => (0.0, 360.0),
            "OklchC" => (0.0, 0.4),
            _ => (0.0, 100.0)
        };
        if (!double.TryParse(box.Text.Trim(),
                System.Globalization.NumberStyles.Float,
                System.Globalization.CultureInfo.InvariantCulture,
                out var value) || !double.IsFinite(value))
        {
            UpdateReadout();
            return;
        }
        value = Math.Clamp(value, min, max);

        if (!ColourEngine.TryHexToRgb(App.State.Color, out var rgb))
        {
            UpdateReadout();
            return;
        }
        var hsv = ColourEngine.RgbToHsv(rgb);
        var hsl = ColourEngine.RgbToHsl(rgb);
        var oklch = ColourEngine.RgbToOklch(rgb);
        var next = field switch
        {
            "R" => rgb with { R = value },
            "G" => rgb with { G = value },
            "B" => rgb with { B = value },
            "HsvH" => ColourEngine.HsvToRgb(hsv with { H = value }),
            "HsvS" => ColourEngine.HsvToRgb(hsv with { S = value / 100 }),
            "HsvV" => ColourEngine.HsvToRgb(hsv with { V = value / 100 }),
            "HslH" => ColourEngine.HslToRgb(hsl with { H = value }),
            "HslS" => ColourEngine.HslToRgb(hsl with { S = value / 100 }),
            "HslL" => ColourEngine.HslToRgb(hsl with { L = value / 100 }),
            "OklchL" => ColourEngine.OklchToRgb(
                oklch with { L = value / 100 }),
            "OklchC" => ColourEngine.OklchToRgb(oklch with { C = value }),
            "OklchH" => ColourEngine.OklchToRgb(oklch with { H = value }),
            _ => rgb
        };
        var hex = ColourEngine.RgbToHex(next);
        if (field is "OklchL" or "OklchC" or "OklchH")
        {
            var targetOklch = field switch
            {
                "OklchL" => oklch with { L = value / 100 },
                "OklchC" => oklch with { C = value },
                _ => oklch with { H = value }
            };
            var back = ColourEngine.RgbToOklch(next);
            var clipped = Math.Abs(back.L - targetOklch.L) > 0.01 ||
                          Math.Abs(back.C - targetOklch.C) > 0.01;
            SetColourFeedback(clipped
                ? $"OKLCH value is outside the sRGB gamut — clipped to nearest hex {hex.ToUpperInvariant()}."
                : null);
        }
        else
        {
            SetColourFeedback(null);
        }
        if (string.Equals(hex, App.State.Color,
                StringComparison.OrdinalIgnoreCase))
        {
            UpdateReadout();
            return;
        }
        PickBaseColour(hex);
    }

    private static int Degrees(double hue)
    {
        var rounded = (int)Math.Round(((hue % 360) + 360) % 360);
        return rounded == 360 ? 0 : rounded;
    }

    private static int Percent(double value) =>
        (int)Math.Round(Math.Clamp(value, 0, 1) * 100);

    /// <summary>
    /// The effective colour after the Advanced Colour transform:
    /// the single OKLCH pipeline (ColourEngine.Apply, the Electron
    /// applyColourEngine port) shared with the LED strip and the
    /// sidebar. No second HSV/HSL pipeline, no inverted gamma.
    /// </summary>
    private static Color EffectiveColour(AppState s) =>
        EffectiveColour(s, s.Color);

    private static Color EffectiveColour(AppState s, string hex)
    {
        if (!ColourEngine.TryHexToRgb(hex, out var baseRgb))
            return Microsoft.UI.Colors.Transparent;
        var rgb = ColourEngine.Apply(baseRgb, s);
        return Color.FromArgb(255,
            (byte)Math.Clamp(Math.Round(rgb.R), 0, 255),
            (byte)Math.Clamp(Math.Round(rgb.G), 0, 255),
            (byte)Math.Clamp(Math.Round(rgb.B), 0, 255));
    }

    // ----------------------------------------------------- persistence

    private string? _storeError;

    /// <summary>Persist favourites/history through the
    /// atomic ColourStore. A refusal (corrupt/future original
    /// preserved) is surfaced in the message area, never hidden
    /// and never overwritten with defaults.</summary>
    private void SaveStore()
    {
        _storeError = _store.Save();
        if (_storeError is not null) UpdateMessage();
    }

    // --------------------------------------------------------- helpers

    private static Brush Res(string key) =>
        (Brush)Application.Current.Resources[key];

    private static Style StyleRes(string key) =>
        (Style)Application.Current.Resources[key];

    private static string? NormalizeHex(string? hex)
    {
        if (string.IsNullOrWhiteSpace(hex)) return null;
        var text = hex.Trim().TrimStart('#');
        if (text.Length != 6) return null;
        foreach (var c in text)
            if (!Uri.IsHexDigit(c)) return null;
        return "#" + text.ToLowerInvariant();
    }

    /// <summary>Invalid hex renders transparent, never a
    /// substituted purple/black: the preview must not invent a
    /// colour the payload does not contain.</summary>
    private static Color ParseHex(string? hex)
    {
        var normalised = NormalizeHex(hex);
        if (normalised is null) return Microsoft.UI.Colors.Transparent;
        return Color.FromArgb(255,
            Convert.ToByte(normalised.Substring(1, 2), 16),
            Convert.ToByte(normalised.Substring(3, 2), 16),
            Convert.ToByte(normalised.Substring(5, 2), 16));
    }

    private static string ToHex(Color c) =>
        FormattableString.Invariant($"#{c.R:x2}{c.G:x2}{c.B:x2}");

    private readonly HashSet<Slider> _draggingSliders = new();

    private void AttachSliderDragGuard(Slider slider)
    {
        slider.AddHandler(UIElement.PointerPressedEvent,
            new Microsoft.UI.Xaml.Input.PointerEventHandler((_, _) => _draggingSliders.Add(slider)), true);
        slider.AddHandler(UIElement.PointerReleasedEvent,
            new Microsoft.UI.Xaml.Input.PointerEventHandler((_, _) => _draggingSliders.Remove(slider)), true);
        slider.PointerCaptureLost += (_, _) => _draggingSliders.Remove(slider);
        slider.PointerCanceled += (_, _) => _draggingSliders.Remove(slider);
    }

    private void SetSliderIfIdle(Slider slider, double value)
    {
        if (!_draggingSliders.Contains(slider) && Math.Abs(slider.Value - value) > 0.001)
            slider.Value = value;
    }
}
