using System.Numerics;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Shapes;
using NrgbWinUI.Controls;
using NrgbWinUI.Models;
using NrgbWinUI.Services;
using Windows.UI;

namespace NrgbWinUI.Pages;

public sealed partial class HomePage : Page
{
    private bool _updating;
    private bool _peripheralsExpanded;
    private bool _loadedOnce;
    private bool _anyStatusActive;
    private bool? _hubShadowExpanded;
    private Storyboard? _pulse;
    private bool _panelAnimating;
    private Storyboard? _panelStoryboard;
    private readonly List<Storyboard> _staggerStoryboards = new();
    private bool _staggerPlayed;
    private bool _applyBusy;
    private double? _pinnedScrollOffset;
    private Microsoft.UI.Dispatching.DispatcherQueueTimer?
        _scrollPinTimer;
    private readonly HashSet<string> _pendingToggles = new();
    private string? _swatchSignature;
    private string? _zonesSignature;
    private string? _peripheralsSignature;

    public HomePage()
    {
        InitializeComponent();
        // Apply scroll pin (see Apply_Click): while pinned, any
        // offset change or late layout puts the page back.
        HomeScroll.ViewChanged += (_, _) => RestorePinnedScroll();
        HomeScroll.LayoutUpdated += (_, _) => RestorePinnedScroll();
        AttachSliderDragGuard(BrightnessSlider);
        AttachSliderDragGuard(SpeedSlider);
        Loaded += (_, _) =>
        {
            // NavigationCacheMode.Required: Loaded refires on every
            // return to Home. Attach pointer/size handlers once only;
            // duplicates made a card click toggle twice (net no-op).
            if (!_loadedOnce)
            {
                _loadedOnce = true;
                AttachCard(MotherboardCard, MotherboardCardTransform, () => false, () => { });
                AttachCard(ArgbCard, ArgbCardTransform, () => false, () => { });
                AttachCard(RamCard, RamCardTransform,
                    () => false, () => { });
                foreach (var content in new[]
                         {
                             MotherboardCardContent, ArgbCardContent,
                             RamCardContent, GpuCardContent, PeripheralsCardContent
                         })
                {
                    content.SizeChanged += (sender, _) =>
                        ClipToCardCorners((Grid)sender);
                }
                PeripheralsPanel.SizeChanged += (_, _) => ClipPanel();
                RootStack.SizeChanged += OnRootSizeChanged;
            }
            foreach (var content in new[]
                     {
                         MotherboardCardContent, ArgbCardContent,
                         RamCardContent, GpuCardContent, PeripheralsCardContent
                     })
                ClipToCardCorners(content);
            OnRootSizeChanged(RootStack, null);
            BuildEffectItems();
            Refresh();
            PlayCardStagger();
        };
        AppController.StateChanged += OnStateChanged;
        Unloaded += (_, _) =>
        {
            AppController.StateChanged -= OnStateChanged;
            _pulse?.Stop();
            _pulse = null;
            _panelStoryboard?.Stop();
            _panelAnimating = false;
            // Never leave a card mid-stagger (faded/raised) for the
            // next visit: stop and settle to the resting state.
            foreach (var sb in _staggerStoryboards) sb.Stop();
            _staggerStoryboards.Clear();
            foreach (var (card, transform) in new[]
                     {
                         (MotherboardCard, MotherboardCardTransform),
                         (ArgbCard, ArgbCardTransform),
                         (RamCard, RamCardTransform),
                         (PeripheralsCard, PeripheralsCardTransform)
                     })
            {
                transform.Y = 0;
                card.Opacity = card == RamCard || card == GpuCard ? 0.7 : 1;
            }
            Refresh();
        };
    }

    // Responsive layout, Electron breakpoints approximated on the
    // content width: device cards 3 cols (xl) / 2 cols (sm) / 1 col,
    // Quick+Zones side by side until narrow, page padding 20/32.
    private void OnRootSizeChanged(object sender, SizeChangedEventArgs? e)
    {
        var width = e?.NewSize.Width ?? RootStack.ActualWidth;
        if (width <= 0) return;
        var pad = width < 720 ? 20 : 32;
        RootStack.Padding = new Thickness(pad, 0, pad, pad);
        var narrow = width < 980;
        QuickZonesGrid.ColumnDefinitions[1].Width =
            narrow ? new GridLength(0)
                : new GridLength(1, GridUnitType.Star);
        QuickZonesGrid.RowDefinitions.Clear();
        if (narrow)
        {
            QuickZonesGrid.RowDefinitions.Add(
                new RowDefinition { Height = GridLength.Auto });
            QuickZonesGrid.RowDefinitions.Add(
                new RowDefinition { Height = GridLength.Auto });
        }
        Grid.SetColumn(ZonesCard, narrow ? 0 : 1);
        Grid.SetRow(ZonesCard, narrow ? 1 : 0);
        ZonesCard.Margin = narrow
            ? new Thickness(0, 24, 0, 0) : new Thickness(0);
        LayoutDeviceCards(width);
    }

    private int _cardColumns;
    private void LayoutDeviceCards(double width)
    {
        var columns = width >= 1280 ? 4 : width >= 640 ? 2 : 1;
        if (columns == _cardColumns) return;
        _cardColumns = columns;
        DeviceCardsGrid.ColumnDefinitions.Clear();
        DeviceCardsGrid.RowDefinitions.Clear();
        DeviceCardsGrid.RowSpacing = 16;
        for (var i = 0; i < columns; i++)
            DeviceCardsGrid.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(1, GridUnitType.Star) });
        var rows = (4 + columns - 1) / columns;
        for (var i = 0; i < rows; i++)
            DeviceCardsGrid.RowDefinitions.Add(
                new RowDefinition { Height = GridLength.Auto });
        var cards = new[] { MotherboardCard, ArgbCard, RamCard, GpuCard };
        for (var i = 0; i < cards.Length; i++)
        {
            Grid.SetColumn(cards[i], i % columns);
            Grid.SetRow(cards[i], i / columns);
        }
    }

    /// <summary>Clips card content (the plain 3px accent bar above
    /// all) to the card's 12px rounded rect, Electron
    /// overflow-hidden style. WinUI Border does not clip children to
    /// its CornerRadius, so without this the bar's square corners
    /// paint outside the card outline. Radius 11 = card 12 minus the
    /// 1px border the content sits inside.</summary>
    private static void ClipToCardCorners(Grid content)
    {
        try
        {
            if (content.ActualWidth <= 0 || content.ActualHeight <= 0)
                return;
            var visual = ElementCompositionPreview.GetElementVisual(content);
            var geometry = visual.Compositor
                .CreateRoundedRectangleGeometry();
            geometry.Size = new Vector2(
                (float)content.ActualWidth, (float)content.ActualHeight);
            geometry.CornerRadius = new Vector2(11, 11);
            visual.Clip = visual.Compositor.CreateGeometricClip(geometry);
        }
        catch
        {
            // Clipping is decoration containment; never break the page.
        }
    }

    private string? _effectCapabilitySignature;

    /// <summary>Effect dropdown from backend capability: effects the
    /// engine does not offer are labelled preview only (selectable
    /// for preview, Apply disabled, never substituted).</summary>
    private void BuildEffectItems()
    {
        _effectCapabilitySignature = string.Join(",",
            App.State.Detect?.Effects ?? new List<string>());
        EffectItems.Children.Clear();
        foreach (var id in EffectRegistry.All.Select(d => d.Id))
        {
            var captured = id;
            var isSelected = id == App.State.Effect;
            var itemContent = new Grid { ColumnSpacing = 12 };
            itemContent.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(1, GridUnitType.Star) });
            itemContent.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(24) });
            var itemLabel = new TextBlock
            {
                Text = AppState.EffectLabel(id)
                    + (App.State.Capability(id).PreviewOnly ? " - preview only" : ""),
                FontSize = 14,
                VerticalAlignment = VerticalAlignment.Center,
                Foreground = new Microsoft.UI.Xaml.Media.SolidColorBrush(
                    Windows.UI.Color.FromArgb(255,244,245,255))
            };
            Grid.SetColumn(itemLabel, 0);
            itemContent.Children.Add(itemLabel);
            if (isSelected)
            {
                var check = PageHelpers.Icon(
                    PageHelpers.CheckIcon, 16,
                    PageHelpers.Res("PrimaryBrush"), 2);
                check.HorizontalAlignment = HorizontalAlignment.Center;
                check.VerticalAlignment = VerticalAlignment.Center;
                Grid.SetColumn(check, 1);
                itemContent.Children.Add(check);
            }
            var item = new Button
            {
                Content = itemContent,
                Opacity = App.State.Capability(id).PreviewOnly ? 0.65 : 1,
                MinHeight = 40,
                HorizontalAlignment = HorizontalAlignment.Stretch,
                HorizontalContentAlignment = HorizontalAlignment.Left,
                Background = isSelected
                    ? PageHelpers.Res("Primary20Brush")
                    : new Microsoft.UI.Xaml.Media.SolidColorBrush(Windows.UI.Color.FromArgb(0,0,0,0)),
                Foreground = new Microsoft.UI.Xaml.Media.SolidColorBrush(Windows.UI.Color.FromArgb(255,244,245,255)),
                BorderThickness = new Thickness(0),
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12,0,12,0),
                FontSize = 14
            };
            item.Click += (_, _) =>
            {
                EffectFlyout.Hide();
                if (_updating) return;
                // Draft selection is immediate (Dawood 2026-12-16):
                // the picked effect shows selected at once - label,
                // colour options, preview and Apply state update
                // synchronously here, not only after Apply and not
                // only via the queued notify (which a slider drag
                // can defer). Hardware changes only on Apply.
                App.State.Effect = captured;
                        PageHelpers.NoteDraftEdited();
                EffectLabel.Text = AppState.EffectLabel(captured);
                ColourSection.Visibility =
                    EffectRegistry.Definition(captured).ColourSource ==
                        EffectColourSource.PickedColour
                        ? Visibility.Visible : Visibility.Collapsed;
                BuildEffectItems();
                Refresh();
                AppController.Notify();
            };
            EffectItems.Children.Add(item);
        }
        EffectItems.Width = Math.Max(260, EffectBox.ActualWidth - 16);
    }

    private bool _refreshAfterDrag;
    private void OnStateChanged() => DispatcherQueue.TryEnqueue(() =>
    {
        if (_draggingSliders.Count > 0) { _refreshAfterDrag = true; return; }
        Refresh();
    });

    // Electron StatusDot soft-pulse: ring behind the 9px status
    // dot, scale 1 -> 2.4, opacity .6 -> 0, 2s ease-out, only on
    // cards whose status is genuinely active (synced). One shared
    // storyboard; rings on inactive cards stay collapsed. Stopped
    // on unload and when nothing is active.
    private void StartPulse()
    {
        if (_pulse is not null || !_anyStatusActive) return;
        try
        {
            if (!new Windows.UI.ViewManagement.UISettings()
                    .AnimationsEnabled)
                return;
        }
        catch { /* default to enabled */ }
        var spline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.01, 0), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) };
        _pulse = new Storyboard();
        foreach (var (ring, scale) in new[]
                 {
                     (MotherboardPulse, MotherboardPulseScale),
                     (ArgbPulse, ArgbPulseScale),
                     (RamPulse, RamPulseScale),
                     (PeripheralsPulse, PeripheralsPulseScale)
                 })
        {
            foreach (var (target, property, from, to) in new[]
                     {
                         ((DependencyObject)ring, "Opacity", 0.6, 0.0),
                         ((DependencyObject)scale, "ScaleX", 1.0, 2.4),
                         ((DependencyObject)scale, "ScaleY", 1.0, 2.4)
                     })
            {
                var anim = new DoubleAnimationUsingKeyFrames
                {
                    RepeatBehavior = RepeatBehavior.Forever
                };
                anim.KeyFrames.Add(new SplineDoubleKeyFrame
                {
                    KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero),
                    Value = from
                });
                anim.KeyFrames.Add(new SplineDoubleKeyFrame
                {
                    KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromSeconds(2)),
                    Value = to, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
                });
                Storyboard.SetTarget(anim, target);
                Storyboard.SetTargetProperty(anim, property);
                _pulse.Children.Add(anim);
            }
        }
        _pulse.Begin();
    }

    private void StopPulse()
    {
        _pulse?.Stop();
        _pulse = null;
    }

    // Electron channelGroupState, truthful card status: Synced /
    // Partially synced only when the backend confirmed those
    // channels and the draft still matches; otherwise Off /
    // Selected / Partially selected / Not selected. Detection
    // alone is never "Active".
    private (bool Active, string Label) ChannelState(
        List<string> channels, string uncontrollableLabel)
    {
        var s = App.State;
        if (channels.Count == 0) return (false, uncontrollableLabel);
        var synced = channels.Count(PageHelpers.IsChannelSynced);
        if (synced == channels.Count) return (true, "Synced");
        if (synced > 0) return (true, "Partially synced");
        if (s.Power.State == LightingPowerState.ConfirmedOff)
            return (false, "Off");
        if (s.Power.State == LightingPowerState.Unavailable)
            return (false, "Unavailable");
        if (s.Power.IsPending) return (false, s.Power.Label);
        var selected = channels.Count(c => s.Selected.Contains(c));
        if (selected == channels.Count) return (false, "Selected");
        if (selected > 0) return (false, "Partially selected");
        return (false, "Not selected");
    }

    // Device card hover (supported only): lift -4, border primary/60,
    // glow shadow, 180ms ease-out (card-hover spec). Card click toggles like Electron;
    // clicks starting on the switch itself are left to the switch.
    private void AttachCard(Border card, TranslateTransform transform,
        Func<bool> supported, Action toggle)
    {
        card.PointerEntered += (_, _) =>
        {
            if (!supported()) return;
            PageHelpers.Animate(transform, "Y", -4, 180);
            card.BorderBrush = PageHelpers.Res("Primary60Brush");
            try
            {
                card.Shadow = null; // sharp pass: no hover halo
                // z=12, not 24: ThemeShadow is uncoloured and wide;
                // a smaller elevation keeps it from spilling over
                // neighbouring cards (Electron shadow-glow is a
                // tight violet 0 0 24px -4px - still approximated).
                card.Translation = Vector3.Zero;
            }
            catch
            {
                // Glow is decoration; never break the page for it.
            }
        };
        card.PointerExited += (_, _) =>
        {
            PageHelpers.Animate(transform, "Y", 0, 180);
            card.ClearValue(Border.BorderBrushProperty); // outline fix: restore GlowCard outline, faint local brush made it vanish after Apply
            card.Shadow = null;
            card.Translation = Vector3.Zero;
        };
        card.PointerPressed += (_, e) =>
        {
            if (!supported()) return;
            if (e.OriginalSource is DependencyObject source &&
                PageHelpers.FindAncestor<ToggleSwitch>(source) is not null)
                return;
            toggle();
        };
    }

    // Fade-up stagger: 40ms per card, 220ms ease-out (page spec),
    // peripheral hub after the three cards. First load only: on
    // return visits the shell page transition already runs, and
    // replaying both reads as flicker. Refresh owns the resting
    // opacity (unsupported cards rest at .7).
    private void PlayCardStagger()
    {
        if (_staggerPlayed) return;
        _staggerPlayed = true;
        try
        {
            if (!new Windows.UI.ViewManagement.UISettings().AnimationsEnabled)
                return;
        }
        catch { /* default to enabled */ }
        var cards = new (Border Card, TranslateTransform Transform)[]
        {
            (MotherboardCard, MotherboardCardTransform),
            (ArgbCard, ArgbCardTransform),
            (RamCard, RamCardTransform),
            (PeripheralsCard, PeripheralsCardTransform)
        };
        for (var i = 0; i < cards.Length; i++)
        {
            var (card, transform) = cards[i];
            var resting = card.Opacity;
            var delay = TimeSpan.FromMilliseconds(i * 40);
            var spline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.2, 0.7), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) };
            var fade = new DoubleAnimationUsingKeyFrames();
            fade.KeyFrames.Add(new SplineDoubleKeyFrame
            {
                KeyTime = KeyTime.FromTimeSpan(delay), Value = 0
            });
            fade.KeyFrames.Add(new SplineDoubleKeyFrame
            {
                KeyTime = KeyTime.FromTimeSpan(
                    delay + TimeSpan.FromMilliseconds(220)),
                Value = resting, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
            });
            Storyboard.SetTarget(fade, card);
            Storyboard.SetTargetProperty(fade, "Opacity");
            var rise = new DoubleAnimationUsingKeyFrames();
            rise.KeyFrames.Add(new SplineDoubleKeyFrame
            {
                KeyTime = KeyTime.FromTimeSpan(delay), Value = 10
            });
            rise.KeyFrames.Add(new SplineDoubleKeyFrame
            {
                KeyTime = KeyTime.FromTimeSpan(
                    delay + TimeSpan.FromMilliseconds(220)),
                Value = 0, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
            });
            Storyboard.SetTarget(rise, transform);
            Storyboard.SetTargetProperty(rise, "Y");
            var storyboard = new Storyboard();
            storyboard.Children.Add(fade);
            storyboard.Children.Add(rise);
            storyboard.Completed += (_, _) =>
            {
                _staggerStoryboards.Remove(storyboard);
                transform.Y = 0;
            };
            _staggerStoryboards.Add(storyboard);
            storyboard.Begin();
        }
    }

    // Accent bar colour transition, 160ms ease-out (icon/status
    // spec). The bar brush is a local instance in XAML so
    // animating its colour cannot leak; reduced motion settles
    // instantly on the true final colour.
    private static void SetAccent(Border accent, bool active)
    {
        if (accent.Background is not SolidColorBrush brush) return;
        var target = active
            ? Color.FromArgb(255, 139, 92, 246)
            : Color.FromArgb(255, 42, 47, 90);
        if (brush.Color == target) return;
        try
        {
            if (!new Windows.UI.ViewManagement.UISettings()
                    .AnimationsEnabled)
            {
                brush.Color = target;
                return;
            }
        }
        catch { /* default to enabled */ }
        var anim = new ColorAnimation
        {
            To = target,
            Duration = new Duration(TimeSpan.FromMilliseconds(160)),
            EasingFunction = new CubicEase
                { EasingMode = EasingMode.EaseOut }
        };
        Storyboard.SetTarget(anim, brush);
        Storyboard.SetTargetProperty(anim, "Color");
        var storyboard = new Storyboard();
        storyboard.Children.Add(anim);
        storyboard.Begin();
    }

    private void Refresh()
    {
        var s = App.State;
        var detect = s.Detect;
        _updating = true;
        try
        {
            // No local banner: the global banner in MainWindow shows
            // App.State.Banner above every page.
            // Preview caption, Electron led-preview: Preview · effect · state.

            // Motherboard card — real model only.
            var mbChannels = PageHelpers.MotherboardChannels();
            MotherboardSubtitle.Text = detect is null
                ? "Detecting…"
                : detect.MotherboardName ?? detect.MotherboardModel ??
                  (detect.ControllerPresent ? "Controller detected" : "Not detected");
            var (mbActive, mbLabel) = ChannelState(mbChannels,
                detect?.ControllerPresent == true ? "Detected" : "Not detected");
            SetStatus(MotherboardDot, MotherboardPulse, MotherboardStatus,
                mbActive, detect is null ? "Detecting…" : mbLabel);
            SetCardState(MotherboardCard, MotherboardAccent, MotherboardIcon,
                supported: mbChannels.Count > 0, active: mbActive);

            // ARGB Headers card — count only when headers were reported.
            var argbChannels = PageHelpers.ArgbChannels();
            ArgbSubtitle.Text = PageHelpers.ArgbSubtitle();
            var (argbActive, argbLabel) = ChannelState(argbChannels,
                PageHelpers.ArgbHeaders().Count > 0 ? "Detected" : "Not detected");
            SetStatus(ArgbDot, ArgbPulse, ArgbStatus,
                argbActive, detect is null ? "Detecting…" : argbLabel);
            ArgbSwitch.IsEnabled = argbChannels.Count > 0 && !_pendingToggles.Contains("argb"); var argbOn = argbChannels.Count > 0 && argbChannels.All(c => s.Selected.Contains(c)); if (ArgbSwitch.IsOn != argbOn) ArgbSwitch.IsOn = argbOn;
            SetCardState(ArgbCard, ArgbAccent, ArgbIcon,
                supported: argbChannels.Count > 0, active: argbActive);

            // RAM — detected only, switch always disabled; claimed only
            // when the engine reported it. Unsupported: opacity .7,
            // muted icon, accent bar stays border colour.
            var ram = PageHelpers.RamDevices();
            if (detect is null)
            {
                RamSubtitle.Text = "Detecting…";
                SetStatus(RamDot, RamPulse, RamStatus, false, "Not detected");
            }
            else if (ram.Count > 0)
            {
                var ramText = PageHelpers.RamPairText(ram);
                RamSubtitle.Text = string.IsNullOrWhiteSpace(ramText)
                    ? "Detected only" : ramText;
                SetStatus(RamDot, RamPulse, RamStatus, false, "DETECTED ONLY");
            }
            else
            {
                RamSubtitle.Text = "Not detected";
                SetStatus(RamDot, RamPulse, RamStatus, false, "Not detected");
            }
            // GPU: real engine detection, BLOCKED / DETECTED ONLY.
        // No verified GPU lighting driver exists in the engine
        // (gpu-write capability is disabled), so no control is
        // offered and nothing is ever written to the GPU.
        var gpu = detect?.Devices.FirstOrDefault(d =>
            d.Category.Equals("gpu", StringComparison.OrdinalIgnoreCase));
        if (detect is null)
        {
            GpuSubtitle.Text = "Detecting\u2026";
            SetStatus(GpuDot, GpuPulse, GpuStatus, false, "Not detected");
        }
        else if (gpu is not null)
        {
            GpuSubtitle.Text = gpu.Name;
            SetStatus(GpuDot, GpuPulse, GpuStatus, false,
                "BLOCKED \u00b7 DETECTED ONLY");
        }
        else
        {
            GpuSubtitle.Text = "Not detected";
            SetStatus(GpuDot, GpuPulse, GpuStatus, false, "Not detected");
        }
        if (GpuSwitch.IsOn) GpuSwitch.IsOn = false;
        GpuSwitch.IsEnabled = false;
        SetCardState(GpuCard, GpuAccent, GpuIcon,
            supported: false, active: false);

        if (RamSwitch.IsOn) RamSwitch.IsOn = false;
            RamSwitch.IsEnabled = false;
            SetCardState(RamCard, RamAccent, RamIcon,
                supported: false, active: false);

            RefreshPeripherals();
            _anyStatusActive = mbActive || argbActive ||
                PeripheralsPulse.Visibility == Visibility.Visible;
            if (_anyStatusActive) StartPulse(); else StopPulse();

            // Quick lighting mirrors Lighting Studio exactly:
            // same shared draft, so an effect
            // change made in Studio shows here (label, tick and
            // colour section) and vice versa.
            var effectSignature = string.Join(",",
                    s.Detect?.Effects ?? new List<string>()) +
                "|" + s.Effect;
            if (_effectCapabilitySignature != effectSignature)
            {
                _effectCapabilitySignature = effectSignature;
                BuildEffectItems();
            }
            EffectLabel.Text = s.PreviewLabel;
            ColourSection.Visibility = s.ShowSwatches
                    ? Visibility.Visible : Visibility.Collapsed;
            // Rebuild only when what the swatches show changed;
            // rebuilding on every notify (e.g. each brightness
            // tick) flickers and drops hover state.
            // Colour selection itself must not rebuild the row:
            // the pressed cell stays alive, the ring slides on the
            // existing cells, and the draft signature mismatch
            // re-enables Apply for the second colour.
            var swatchSignature = string.Join("|",
                s.ExactColourMode, s.ColourSaturation, s.ColourLightness,
                s.Gamma, s.RedGain, s.GreenGain, s.BlueGain);
            if (swatchSignature != _swatchSignature)
            {
                _swatchSignature = swatchSignature;
                PageHelpers.BuildSwatches(SwatchPanel, SwatchRingCanvas, () =>
                {
                    // Park focus on the safe non-editable Custom colour button
                    // before Notify/Refresh so empty focus never jumps to Profile.
                    CustomColourButton.Focus(FocusState.Programmatic);
                    AppController.Notify();
                });
            }
            else
            {
                PageHelpers.SyncSelectionRing(
                    SwatchPanel, SwatchRingCanvas);
            }
            CustomColourRow.Visibility = Visibility.Visible;
            CustomColourHex.Text = ColourEngine.ApplyHex(s.Color, s);
            if (!_draggingSliders.Contains(BrightnessSlider) &&
                Math.Abs(BrightnessSlider.Value - s.Brightness) > 0.001)
                BrightnessSlider.Value = s.Brightness;
            BrightnessValue.Text = $"{s.Brightness}%";
            if (!_draggingSliders.Contains(SpeedSlider) &&
                Math.Abs(SpeedSlider.Value - s.Speed) > 0.001)
                SpeedSlider.Value = s.Speed;
            SpeedValue.Text = $"{s.Speed}";
            SpeedSlider.IsEnabled = s.ShowSpeed && !s.Applying;
            BrightnessSlider.IsEnabled = !s.Applying;
            // Preview-only effects (not offered by the engine) can
            // be previewed but never applied or substituted.
            // Apply is also disabled while lighting is off or
            // nothing is selected, with the reason on the button
            // (Electron quick-lighting), never a silent banner-only
            // click and never lighting zones while the pill says
            // disabled.
            var previewOnly = s.CurrentCapability.PreviewOnly;
            var applyReason = PageHelpers.ApplyDisabledReason();
            // Applied / Apply to device (Dawood, 2026-12-17):
            // "Applied" disabled+grey only while this exact
            // selection is confirmed on the device; any change
            // flips it to an enabled "Apply to device", and a
            // failed apply never reads "Applied".
            var presentation = PageHelpers.ApplyPresentation(
                applyReason ?? (previewOnly
                    ? "Preview only" : null));
            // While Apply is in flight, keep the button enabled (guarded
            // by _applyBusy) so WinUI never drops focus onto ProfileCombo.
            // When settled and genuinely disabled ("Applied"), park focus
            // on the non-editable ApplyFocusSink in the exact same spot
            // BEFORE disabling ApplyButton so focus never jumps to Profile.
            if (_applyBusy || s.Applying)
            {
                ApplyButton.IsEnabled = true;
                ApplyButton.Opacity = 0.72;
                ApplyButton.Background =
                    PageHelpers.ApplyButtonBackground(false);
                ApplyLabel.Text = "Applying\u2026";
            }
            else
            {
                ApplyButton.Opacity = 1.0;
                if (!presentation.IsEnabled &&
                    ApplyButton.FocusState != FocusState.Unfocused)
                {
                    var offset = _pinnedScrollOffset ?? HomeScroll.VerticalOffset;
                    _pinnedScrollOffset = offset;
                    ApplyFocusSink.Focus(FocusState.Programmatic);
                    DispatcherQueue.TryEnqueue(() =>
                        HomeScroll.ChangeView(null, offset, null, true));
                    ReleaseScrollPinSoon();
                }
                ApplyButton.IsEnabled = presentation.IsEnabled;
                ApplyButton.Background =
                    PageHelpers.ApplyButtonBackground(
                        presentation.IsApplied);
                ApplyLabel.Text = presentation.Label;
            }
            ToolTipService.SetToolTip(ApplyButton,
                presentation.IsApplied
                    ? "This selection is already applied to the device."
                    : previewOnly
                        ? "Preview only \u2014 the Neuro Engine does " +
                          "not offer this effect on this hardware."
                        : applyReason ??
                              "Apply the current selection to the device.");
            ApplyMessage.Text = previewOnly
                    && string.IsNullOrEmpty(s.LastApplyMessage)
                ? "Preview only — the Neuro Engine does not offer "
                  + "this effect on this hardware, so nothing is sent."
                : s.LastApplyMessage ?? "";
            ApplyMessage.Visibility =
                string.IsNullOrEmpty(ApplyMessage.Text)
                    ? Visibility.Collapsed : Visibility.Visible;

            var zonesSignature = string.Join("|",
                detect?.MotherboardModel, detect?.BackendUnavailable,
                string.Join(",", (detect?.Headers ?? new List<HeaderInfo>())
                    .Select(h => $"{h.Key}:{h.Label}:" +
                                 $"{h.ConfiguredLeds}:{h.Status}")),
                string.Join(",", detect?.ControllableChannels
                                 ?? new List<string>()),
                string.Join(",", s.Selected),
                string.Join(",", s.Applied), s.LightingEnabled,
                PageHelpers.DraftSignature());
            if (zonesSignature != _zonesSignature)
            {
                _zonesSignature = zonesSignature;
                PageHelpers.BuildZones(ZonesPanel);
            }
        }
        finally
        {
            _updating = false;
        }
    }

    // Device icons are pure white (Dawood, 2026-12-17).
    private static readonly SolidColorBrush WhiteIconBrush =
        new(Windows.UI.Color.FromArgb(255, 255, 255, 255));

    private static void SetCardState(Border card, Border accent,
        Microsoft.UI.Xaml.Shapes.Path icon, bool supported, bool active)
    {
        card.Opacity = supported ? 1 : 0.7;
        icon.Stroke = WhiteIconBrush;
        SetAccent(accent, active);
    }

    private static void SetStatus(Ellipse dot, Ellipse pulse,
        TextBlock label, bool active, string text)
    {
        dot.Fill = PageHelpers.Res(active ? "SuccessBrush" : "BorderBrush");
        pulse.Visibility = active ? Visibility.Visible : Visibility.Collapsed;
        label.Text = text;
        label.Foreground = PageHelpers.Res(active ? "TextBrush" : "MutedBrush");
    }

    // ---------- peripheral hub ----------

    private void RefreshPeripherals()
    {
        var s = App.State;
        var detect = s.Detect;
        var peripherals = PageHelpers.PeripheralDevices();
        var present = peripherals.Count > 0;
        // Active only with a real controllable/colour path: the
        // grouped channel explicitly authorised by the engine.
        // PENDING CAPTURE devices are Detected, never Active, and
        // their Apply master effect stays disabled (zero writes).
        var controllable = present && PageHelpers.PeripheralsControllable();
        var syncSelected = s.Selected.Contains("peripherals");
        var syncApplied = PageHelpers.IsChannelSynced("peripherals");

        SetAccent(PeripheralsAccent, present);
        PeripheralsCard.Opacity = present ? 1 : 0.9;
        if (_peripheralsExpanded) PeripheralsCard.BorderBrush = PageHelpers.Res("Primary60Brush"); else PeripheralsCard.ClearValue(Border.BorderBrushProperty);

        var categories = peripherals
            .Select(PageHelpers.PeripheralCategory).ToHashSet();
        SetTrio(TrioKeyboardTile, TrioKeyboardIcon, "Keyboard",
            categories.Contains("keyboard"));
        SetTrio(TrioMouseTile, TrioMouseIcon, "Mouse",
            categories.Contains("mouse"));
        SetTrio(TrioHeadphonesTile, TrioHeadphonesIcon, "Headphones",
            categories.Contains("headset"));

        if (detect is null)
        {
            PeripheralsStatus.Text = "Detecting…";
            PeripheralsStatus.Foreground = PageHelpers.Res("MutedBrush");
            PeripheralsDot.Fill = PageHelpers.Res("BorderBrush");
            PeripheralsPulse.Visibility = Visibility.Collapsed;
            PeripheralsDetail.Text = "";
        }
        else if (present)
        {
            // Detection is not control, and control is not sync:
            // green/pulse only when the grouped channel is confirmed
            // synced; controllable-but-unsynced stays muted.
            PeripheralsStatus.Text = !controllable ? "Detected"
                : syncApplied ? "Synced"
                : syncSelected ? "Selected" : "Not synced";
            PeripheralsStatus.Foreground = PageHelpers.Res(
                syncApplied ? "SuccessBrush" : "MutedBrush");
            PeripheralsDot.Fill = PageHelpers.Res(
                syncApplied ? "SuccessBrush" : "BorderBrush");
            PeripheralsPulse.Visibility = syncApplied
                ? Visibility.Visible : Visibility.Collapsed;
            PeripheralsDetail.Text =
                $"{peripherals.Count} device{(peripherals.Count == 1 ? "" : "s")} detected — " +
                string.Join(", ", peripherals.Select(p => p.Name));
        }
        else
        {
            PeripheralsStatus.Text = "Not detected";
            PeripheralsStatus.Foreground = PageHelpers.Res("MutedBrush");
            PeripheralsDot.Fill = PageHelpers.Res("BorderBrush");
            PeripheralsPulse.Visibility = Visibility.Collapsed;
            PeripheralsDetail.Text =
                "No keyboard, mouse or headphones reported by the Neuro Engine yet";
        }

        // Sync chip only when present and controllable.
        PeripheralsSyncChip.Visibility = present && controllable
            ? Visibility.Visible : Visibility.Collapsed;
        if (present && controllable)
            SetChip(PeripheralsSyncChip, PeripheralsSyncChipText,
                syncApplied ? "Synced" : syncSelected ? "Selected" : "Not synced",
                syncApplied ? "success" : syncSelected ? "primary" : "muted");

        PageHelpers.Animate(PeripheralsChevronRotate, "Angle",
            _peripheralsExpanded ? 180 : 0, 200);
        PeripheralsChevronBorder.BorderBrush = PageHelpers.Res(
            _peripheralsExpanded ? "Primary60Brush" : "BorderBrush");
        PeripheralsChevron.Stroke = WhiteIconBrush;
        if (!_panelAnimating)
        {
            PeripheralsPanel.Visibility = _peripheralsExpanded
                ? Visibility.Visible : Visibility.Collapsed;
            // Never leave an expanded panel stuck at an interrupted
            // animation height (section looked like it would not open).
            if (_peripheralsExpanded) PeripheralsPanel.Height = double.NaN;
        }
        AutomationProperties.SetName(PeripheralsHeader,
            _peripheralsExpanded
                ? "Collapse keyboard, mouse and headphones"
                : "Expand keyboard, mouse and headphones");
        // Expanded hub lifts with a resting-style shadow; collapsed
        // returns to the shell-applied resting shadow on next nav.
        if (_hubShadowExpanded != _peripheralsExpanded)
        {
            _hubShadowExpanded = _peripheralsExpanded;
            try
            {
                PeripheralsCard.Shadow = null; PeripheralsCard.Translation = Vector3.Zero;
            }
            catch { /* shadow is decoration */ }
        }

        // Sync row: switch disabled unless controllable.
        PeripheralsSyncNote.Text = !present
            ? "Nothing to sync yet — this switches on once a device is detected and its lighting control is verified."
            : controllable
                ? "Keyboard, mouse and headphones share one grouped channel, so they always sync together — this one switch covers all of them."
                : "Sync is unavailable: the Neuro Engine can see these devices, but their lighting control is not verified yet.";
        PeripheralsSyncTile.Background = PageHelpers.Res(
            controllable ? "Primary10Brush" : "SecondaryBrush");
        PeripheralsSyncTile.BorderBrush = PageHelpers.Res(
            controllable ? "Primary60Brush" : "BorderBrush");
        PeripheralsSyncIcon.Stroke = WhiteIconBrush;
        PeripheralsSyncSwitch.IsEnabled = controllable &&
            !_pendingToggles.Contains("peripherals");
        // Detected-only (pending capture) must look disabled:
        // dark/faded, never like an enabled white toggle.
        PeripheralsSyncSwitch.Opacity = controllable ? 1 : 0.35;
        var periphOn = controllable && syncSelected;
        if (PeripheralsSyncSwitch.IsOn != periphOn) PeripheralsSyncSwitch.IsOn = periphOn;

        BuildPeripheralsList(peripherals, controllable, syncSelected, syncApplied);
    }

    private static void SetTrio(Border tile, Microsoft.UI.Xaml.Shapes.Path icon,
        string label, bool found)
    {
        tile.Background = PageHelpers.Res(found ? "Primary10Brush" : "SecondaryBrush");
        tile.BorderBrush = PageHelpers.Res(found ? "Primary60Brush" : "BorderBrush");
        tile.Opacity = found ? 1 : 0.6;
        icon.Stroke = WhiteIconBrush;
        AutomationProperties.SetName(tile,
            $"{label}: {(found ? "detected" : "not detected")}");
    }

    private static void SetChip(Border chip, TextBlock text,
        string label, string kind)
    {
        text.Text = label;
        (chip.Background, chip.BorderBrush, text.Foreground) = kind switch
        {
            "success" => (PageHelpers.Res("Success10Brush"),
                PageHelpers.Res("Success40Brush"),
                PageHelpers.Res("SuccessBrush")),
            "primary" => (PageHelpers.Res("Primary10Brush"),
                PageHelpers.Res("Primary60Brush"),
                PageHelpers.Res("PrimaryBrush")),
            _ => (PageHelpers.Res("SecondaryBrush"),
                PageHelpers.Res("BorderBrush"),
                PageHelpers.Res("MutedBrush"))
        };
    }

    private void BuildPeripheralsList(List<NamedDevice> peripherals,
        bool controllable, bool syncSelected, bool syncApplied)
    {
        // Skip the full row rebuild when nothing it shows changed
        // (Refresh runs on every state notify).
        var signature = string.Join("|", _peripheralsExpanded,
            controllable, syncSelected, syncApplied,
            App.State.LightingEnabled, App.State.Detect is null,
            string.Join(",", peripherals.Select(
                d => $"{d.Name}:{d.Detail}")));
        if (signature == _peripheralsSignature) return;
        _peripheralsSignature = signature;
        PeripheralsList.Children.Clear();
        if (!_peripheralsExpanded) return;

        if (peripherals.Count == 0)
        {
            var stack = new StackPanel { Spacing = 4 };
            stack.Children.Add(new TextBlock
            {
                Text = App.State.Detect is null
                    ? "Detecting hardware…"
                    : "No keyboard, mouse or headphones detected yet",
                FontSize = 16,
                FontWeight = FontWeights.Medium,
                Foreground = PageHelpers.Res("TextBrush")
            });
            if (App.State.Detect is not null)
                stack.Children.Add(new TextBlock
                {
                    Text = "The Neuro Engine has not reported a keyboard, mouse or " +
                           "headphone on this system, so there is nothing to sync or " +
                           "colour yet. Devices will appear here automatically once " +
                           "the Neuro Engine detects them — their lighting status is " +
                           "confirmed at detection, never claimed in advance.",
                    FontSize = 13,
                    Foreground = PageHelpers.Res("MutedBrush"),
                    TextWrapping = TextWrapping.Wrap,
                    MaxWidth = 672,
                    HorizontalAlignment = HorizontalAlignment.Left
                });
            PeripheralsList.Children.Add(stack);
            return;
        }

        for (var i = 0; i < peripherals.Count; i++)
        {
            var device = peripherals[i];
            var category = PageHelpers.PeripheralCategory(device);
            var categoryLabel = category switch
            {
                "mouse" => "Mouse",
                "headset" => "Headphones",
                "mousepad" => "Mousepad",
                _ => "Keyboard"
            };
            var note = string.IsNullOrWhiteSpace(device.Detail)
                ? controllable
                    ? "Verified control"
                    : "Lighting control not verified yet"
                : device.Detail;

            var row = new Grid
            {
                ColumnSpacing = 16,
                MinHeight = 68,
                Padding = new Thickness(0, i == 0 ? 0 : 14, 0, 14)
            };
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            row.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(1, GridUnitType.Star) });
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            if (i > 0)
            {
                var divider = new Border
                {
                    Height = 1,
                    Margin = new Thickness(56, -14, 0, 0),
                    VerticalAlignment = VerticalAlignment.Top,
                    Background = PageHelpers.Res("BorderBrush")
                };
                Grid.SetColumnSpan(divider, 3);
                row.Children.Add(divider);
            }

            var tile = new Border
            {
                Width = 40,
                Height = 40,
                CornerRadius = new CornerRadius(11),
                Background = PageHelpers.Res(
                    controllable ? "Primary10Brush" : "SecondaryBrush"),
                BorderBrush = PageHelpers.Res(
                    controllable ? "Primary60Brush" : "BorderBrush"),
                BorderThickness = new Thickness(1),
                VerticalAlignment = VerticalAlignment.Center,
                Child = PageHelpers.Icon(
                    category switch
                    {
                        "mouse" => PageHelpers.MouseIcon,
                        "headset" => PageHelpers.HeadphonesIcon,
                        "mousepad" => PageHelpers.RectangleHorizontalIcon,
                        _ => PageHelpers.KeyboardIcon
                    },
                    22,
                    PageHelpers.Res(controllable ? "PrimaryBrush" : "MutedBrush"))
            };
            ((Viewbox)tile.Child).HorizontalAlignment = HorizontalAlignment.Center;
            ((Viewbox)tile.Child).VerticalAlignment = VerticalAlignment.Center;
            Grid.SetColumn(tile, 0);
            row.Children.Add(tile);

            var stack = new StackPanel
            {
                Spacing = 2,
                VerticalAlignment = VerticalAlignment.Center
            };
            stack.Children.Add(new TextBlock
            {
                Text = device.Name,
                FontSize = 16,
                LineHeight = 21,
                MaxLines = 1,
                FontWeight = FontWeights.Medium,
                Foreground = PageHelpers.Res("TextBrush"),
                TextTrimming = TextTrimming.CharacterEllipsis
            });
            stack.Children.Add(new TextBlock
            {
                Text = $"{categoryLabel} · {note}",
                FontSize = 13,
                LineHeight = 20,
                Foreground = PageHelpers.Res("MutedBrush"),
                TextWrapping = TextWrapping.Wrap
            });
            Grid.SetColumn(stack, 1);
            row.Children.Add(stack);

            var chips = new StackPanel
            {
                Orientation = Orientation.Horizontal,
                Spacing = 8,
                HorizontalAlignment = HorizontalAlignment.Right,
                VerticalAlignment = VerticalAlignment.Center
            };
            if (controllable)
            {
                var syncChipText = new TextBlock
                {
                    FontSize = 12,
                    LineHeight = 16,
                    FontWeight = FontWeights.Medium,
                    TextAlignment = TextAlignment.Center,
                    HorizontalAlignment = HorizontalAlignment.Center,
                    VerticalAlignment = VerticalAlignment.Center
                };
                var syncChip = new Border
                {
                    CornerRadius = new CornerRadius(8),
                    Padding = new Thickness(12, 4, 12, 4),
                    MinHeight = 26,
                    VerticalAlignment = VerticalAlignment.Center,
                    BorderThickness = new Thickness(1),
                    Child = syncChipText
                };
                SetChip(syncChip, syncChipText,
                    syncApplied ? "Synced" : syncSelected ? "Selected" : "Not synced",
                    syncApplied ? "success" : syncSelected ? "primary" : "muted");
                chips.Children.Add(syncChip);
            }
            var statusChipText = new TextBlock
            {
                FontSize = 12,
                LineHeight = 16,
                FontWeight = FontWeights.Medium,
                TextAlignment = TextAlignment.Center,
                HorizontalAlignment = HorizontalAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center
            };
            var statusChip = new Border
            {
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12, 4, 12, 4),
                MinHeight = 26,
                VerticalAlignment = VerticalAlignment.Center,
                BorderThickness = new Thickness(1),
                Child = statusChipText
            };
            SetChip(statusChip, statusChipText,
                controllable ? "Controllable" : "Detected",
                controllable ? "success" : "muted");
            chips.Children.Add(statusChip);
            Grid.SetColumn(chips, 2);
            row.Children.Add(chips);

            // No per-device "Apply colour" button: mouse and keyboard
            // each carried a duplicate (text cut at 132px) for what is
            // really one grouped channel. There is exactly one Apply
            // on Home -- the main "Apply to devices" button, clean
            // centred text -- and the sync switch above selects this
            // grouped channel for it. Zero writes from these rows.

            PeripheralsList.Children.Add(row);
        }
    }

    // ---------- handlers ----------

    // A toggle shows the requested position immediately, but the
    // switch disables while the selection is queued/confirmed and
    // Refresh then restores the engine-confirmed truth; the
    // Synced label/pulse never move before confirmation.
    private async Task ToggleChannelsAsync(string key,
        ToggleSwitch toggle, string[] channels)
    {
        if (channels.Length == 0 || !_pendingToggles.Add(key))
        {
            Refresh();
            return;
        }
        toggle.IsEnabled = false;
        try
        {
            if (toggle.IsOn)
                await PageHelpers.QueueSelectAsync(channels);
            else
                await PageHelpers.QueueDeselectAsync(channels);
        }
        finally
        {
            _pendingToggles.Remove(key);
            Refresh();
        }
    }

    private async void ArgbSwitch_Toggled(object sender, RoutedEventArgs e)
    {
        if (_updating) return;
        await ToggleChannelsAsync("argb", ArgbSwitch, PageHelpers.ArgbChannels().ToArray());
    }

    private void PeripheralsHeader_Click(object sender, RoutedEventArgs e)
    {
        _peripheralsExpanded = !_peripheralsExpanded;
        Refresh();
        AnimatePanel(_peripheralsExpanded);
        if (_peripheralsExpanded) BringPeripheralsIntoView();
    }

    // The hub sits below the fold at small window heights: expanding
    // it without scrolling left the panel off-screen, so the section
    // looked like it did not open. Scroll the card to the top of the
    // viewport on expand; design/layout are unchanged.
    private void BringPeripheralsIntoView()
    {
        DispatcherQueue.TryEnqueue(() =>
        {
            try
            {
                // Deterministic scroll: card top to viewport top.
                // StartBringIntoView only scrolls the minimum, which
                // left the keyboard/mouse rows below the fold.
                var top = PeripheralsCard.TransformToVisual(RootStack)
                    .TransformPoint(new Windows.Foundation.Point(0, 0)).Y;
                HomeScroll.ChangeView(null, Math.Max(0, top - 8), null, false);
            }
            catch { /* scrolling is a convenience, never break expand */ }
        });
    }

    // Hub expand/collapse: 200ms height animation (expand spec) with a
    // Composition clip so rows never paint outside the card while
    // it moves; chevron/border/shadow are driven in Refresh.
    private readonly HashSet<Slider> _draggingSliders = new();

    private void AttachSliderDragGuard(Slider slider)
    {
        slider.AddHandler(UIElement.PointerPressedEvent,
            new Microsoft.UI.Xaml.Input.PointerEventHandler((_, _) => _draggingSliders.Add(slider)), true);
        slider.AddHandler(UIElement.PointerReleasedEvent,
            new Microsoft.UI.Xaml.Input.PointerEventHandler((_, _) =>
            {
                _draggingSliders.Remove(slider);
                if (_draggingSliders.Count == 0)
                {
                    _refreshAfterDrag = false;
                    AppController.Notify();
                }
            }), true);
        slider.PointerCaptureLost += (_, _) => _draggingSliders.Remove(slider);
        slider.PointerCanceled += (_, _) => _draggingSliders.Remove(slider);
    }

    private void ClipPanel()
    {
        try
        {
            var visual = ElementCompositionPreview
                .GetElementVisual(PeripheralsPanel);
            if (!_panelAnimating)
            {
                visual.Clip = null;
                return;
            }
            if (PeripheralsPanel.ActualWidth <= 0) return;
            var geometry = visual.Compositor.CreateRectangleGeometry();
            geometry.Size = new Vector2(
                (float)PeripheralsPanel.ActualWidth,
                (float)Math.Max(0, PeripheralsPanel.ActualHeight));
            visual.Clip = visual.Compositor.CreateGeometricClip(geometry);
        }
        catch { /* clip is containment decoration */ }
    }

    private void AnimatePanel(bool expand)
    {
        _panelStoryboard?.Stop();
        var animations = true;
        try
        {
            animations = new Windows.UI.ViewManagement.UISettings()
                .AnimationsEnabled;
        }
        catch { /* default to enabled */ }
        if (!animations || PeripheralsCard.ActualWidth <= 0)
        {
            _panelAnimating = false;
            PeripheralsPanel.Height = double.NaN;
            PeripheralsPanel.Visibility = expand
                ? Visibility.Visible : Visibility.Collapsed;
            ClipPanel();
            return;
        }
        double from, to;
        if (expand)
        {
            PeripheralsPanel.Visibility = Visibility.Visible;
            PeripheralsPanel.Height = double.NaN;
            PeripheralsPanel.Measure(new Windows.Foundation.Size(
                (float)PeripheralsCard.ActualWidth, float.PositiveInfinity));
            to = PeripheralsPanel.DesiredSize.Height;
            if (to <= 0)
            {
                _panelAnimating = false;
                PeripheralsPanel.Height = double.NaN;
                ClipPanel();
                return;
            }
            from = 0;
            PeripheralsPanel.Height = 0;
        }
        else
        {
            from = PeripheralsPanel.ActualHeight;
            to = 0;
            PeripheralsPanel.Height = from;
        }
        _panelAnimating = true;
        ClipPanel();
        var anim = new DoubleAnimationUsingKeyFrames { EnableDependentAnimation = true };
        anim.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero), Value = from
        });
        anim.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(200)),
            Value = to, KeySpline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.01, 0), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) }
        });
        Storyboard.SetTarget(anim, PeripheralsPanel);
        Storyboard.SetTargetProperty(anim, "Height");
        _panelStoryboard = new Storyboard();
        _panelStoryboard.Children.Add(anim);
        _panelStoryboard.Completed += (_, _) =>
        {
            _panelAnimating = false;
            PeripheralsPanel.Height = double.NaN;
            PeripheralsPanel.Visibility = _peripheralsExpanded
                ? Visibility.Visible : Visibility.Collapsed;
            ClipPanel();
            Refresh();
            if (_peripheralsExpanded) BringPeripheralsIntoView();
        };
        _panelStoryboard.Begin();
        // Settle fallback: if the storyboard is interrupted
        // (navigation, window resize, reduced-motion flip) the
        // panel must never stay stuck at height 0 looking like
        // the keyboard menu does not open. Force the final
        // state shortly after the 200ms animation should end.
        var settle = new DispatcherTimer
        {
            Interval = TimeSpan.FromMilliseconds(320)
        };
        settle.Tick += (_, _) =>
        {
            settle.Stop();
            if (_panelAnimating)
            {
                _panelAnimating = false;
                PeripheralsPanel.Height = double.NaN;
                PeripheralsPanel.Visibility = _peripheralsExpanded
                    ? Visibility.Visible : Visibility.Collapsed;
                ClipPanel();
                Refresh();
            }
            if (_peripheralsExpanded) BringPeripheralsIntoView();
        };
        settle.Start();
    }

    private async void PeripheralsSyncSwitch_Toggled(object sender, RoutedEventArgs e)
    {
        if (_updating || !PageHelpers.PeripheralsControllable()) return;
        if (!_pendingToggles.Add("peripherals")) return;
        PeripheralsSyncSwitch.IsEnabled = false;
        try
        {
            if (PeripheralsSyncSwitch.IsOn &&
                !App.State.Selected.Contains("peripherals"))
                await PageHelpers.QueueSelectAsync(new[] { "peripherals" });
            else if (!PeripheralsSyncSwitch.IsOn &&
                     App.State.Selected.Contains("peripherals"))
                await PageHelpers.QueueDeselectAsync(new[] { "peripherals" });
        }
        finally
        {
            _pendingToggles.Remove("peripherals");
            Refresh();
        }
    }


    private void BrightnessSlider_ValueChanged(object sender,
        Microsoft.UI.Xaml.Controls.Primitives.RangeBaseValueChangedEventArgs e)
    {
        if (_updating) return;
        App.State.Brightness = (int)BrightnessSlider.Value;
        PageHelpers.NoteDraftEdited();
        BrightnessValue.Text = $"{App.State.Brightness}%";
        // No notify while dragging: even a coalesced refresh landing
        // mid-drag (pause while holding) shifted the whole menu.
        // Preview reads state every frame, so motion stays live;
        // the release handler notifies once the drag ends.
        if (!_draggingSliders.Contains(BrightnessSlider))
            AppController.NotifyCoalesced();
    }

    private void SpeedSlider_ValueChanged(object sender,
        Microsoft.UI.Xaml.Controls.Primitives.RangeBaseValueChangedEventArgs e)
    {
        if (_updating || !App.State.ShowSpeed) return;
        var speed = (int)Math.Round(SpeedSlider.Value);
        if (speed is < 0 or > 100) return;
        App.State.Speed = speed;
        PageHelpers.NoteDraftEdited();
        SpeedValue.Text = $"{App.State.Speed}";
        if (!_draggingSliders.Contains(SpeedSlider))
            AppController.NotifyCoalesced();
    }

    private void RestorePinnedScroll()
    {
        if (_pinnedScrollOffset is double offset)
        {
            var max = HomeScroll.ScrollableHeight;
            var target = max > 0 ? Math.Clamp(offset, 0, max) : offset;
            if (Math.Abs(HomeScroll.VerticalOffset - target) > 0.5)
                HomeScroll.ChangeView(null, target, null, true);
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
        // Duplicate clicks must not queue a second hardware send;
        // the button disables at once and Refresh re-enables it
        // only from the confirmed Applying state.
        if (_applyBusy) return;
        _applyBusy = true;
        // Page must stay where it is after Apply (Dawood,
        // 2026-12-17): disabling the focused Apply button
        // moved focus to the top and the ScrollViewer
        // followed it. Keep focus on the scroller and
        // restore the exact offset afterwards.
        // Root cause of the page jumping to the top on Apply
        // (found 2026-12-17, with evidence): the ScrollViewer
        // is not keyboard-focusable (UIA IsKeyboardFocusable=
        // False), so calling Focus() on the scroller never moved focus off
        // the Apply button; disabling the focused button moved
        // focus to the top of the page and the scroller
        // followed, and the single ChangeView restore could
        // run before the rebuilt zones had laid out, so it
        // clamped to the top. Fix: pin the offset for the
        // whole apply plus a short settle window; ViewChanged
        // and LayoutUpdated put it back whenever anything
        // moves it, then the pin releases.
        var hadFocus = ApplyButton.FocusState != FocusState.Unfocused;
        _pinnedScrollOffset = HomeScroll.VerticalOffset;
        var scrollOffset = _pinnedScrollOffset.Value;
        ApplyButton.Opacity = 0.72;
        ApplyLabel.Text = "Applying\u2026";
        try { await PageHelpers.QueueApplyAsync(); }
        finally
        {
            _applyBusy = false;
            Refresh();
            if (hadFocus && ApplyButton.IsEnabled)
                ApplyButton.Focus(FocusState.Programmatic);
            DispatcherQueue.TryEnqueue(() =>
                HomeScroll.ChangeView(null, scrollOffset, null, true));
            ReleaseScrollPinSoon();
        }
    }

    private void StudioShortcut_Click(object sender, RoutedEventArgs e)
    {
        if (MainWindow.Instance is not null)
            MainWindow.Instance.NavigateTo(NavId.LightingStudio);
        else
            Frame?.Navigate(typeof(LightingStudioPage));
    }

    /// <summary>Custom colour picker (Electron quick-lighting):
    /// same ColorPicker flyout as Lighting Studio; picking is a
    /// draft edit only, nothing is sent until Apply.</summary>
    private void CustomColour_Click(object sender, RoutedEventArgs e)
    {
        var picker = new ColorPicker
        {
            Color = PageHelpers.ParseHex(ColourEngine.ApplyHex(App.State.Color, App.State)),
            IsAlphaEnabled = false,
            IsColorSpectrumVisible = true,
            IsColorPreviewVisible = true,
            IsHexInputVisible = true
        };
        picker.ColorChanged += (_, args) =>
        {
            var c = args.NewColor;
            var pickedHex = $"#{c.R:X2}{c.G:X2}{c.B:X2}";
            if (string.Equals(pickedHex,
                    ColourEngine.ApplyHex(App.State.Color, App.State),
                    StringComparison.OrdinalIgnoreCase)) return;
            App.State.ExactColourMode = true;
            App.State.Color = ColourEngine.BaseHexForEffective(
                new RgbColour(c.R, c.G, c.B), App.State);
                PageHelpers.NoteDraftEdited();
            CustomColourHex.Text =
                ColourEngine.ApplyHex(App.State.Color, App.State);
            AppController.Notify();
        };
        var content = new StackPanel { Spacing = 8 };
        content.Children.Add(new TextBlock
        {
            Text = "Custom colour",
            FontSize = 13,
            FontWeight = FontWeights.SemiBold,
            Foreground = PageHelpers.Res("TextBrush")
        });
        content.Children.Add(picker);
        var flyout = new Flyout { Content = content };
        flyout.Closed += (_, _) =>
        {
            // Restore focus to CustomColourButton on every close path
            // (Esc, outside light-dismiss, toggle) so WinUI never falls
            // back to ProfileCombo when focus is empty.
            DispatcherQueue.TryEnqueue(() =>
                CustomColourButton.Focus(FocusState.Programmatic));
        };
        flyout.ShowAt(CustomColourButton);
    }
}
