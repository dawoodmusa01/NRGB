using System.Numerics;
using Microsoft.UI.Composition;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using NrgbWinUI.Models;
using NrgbWinUI.Services;
using Windows.UI;
using Windows.UI.ViewManagement;

namespace NrgbWinUI;

public sealed partial class MainWindow : Window
{
    private readonly Dictionary<NavId, (Type Page, string Title, string Subtitle)> _pages = new()
    {
        [NavId.Home] = (typeof(Pages.HomePage), "Dashboard",
            "Overview of every connected lighting device."),
        [NavId.LightingStudio] = (typeof(Pages.LightingStudioPage), "Lighting Studio",
            "Craft effects and push them to your rig."),
        [NavId.Compatibility] = (typeof(Pages.CompatibilityPage), "Compatibility",
            "Hardware support detected on this system."),
        [NavId.Settings] = (typeof(Pages.SettingsPage), "Settings",
            "Startup, power and performance preferences."),
        [NavId.About] = (typeof(Pages.AboutPage), "About",
            "Version and build information.")
    };

    private readonly Dictionary<NavId, Button[]> _navButtons;
    private readonly Dictionary<NavId, Microsoft.UI.Xaml.Shapes.Path> _navIcons;
    private readonly Dictionary<NavId, Microsoft.UI.Xaml.Shapes.Path> _topNavIcons;
    // Duotone accent layer (Dawood reference 2026-12-15 18:26):
    // purple inner detail over the white outer outline; lavender
    // on the active purple row. Lighting Studio active in his
    // reference snippet is the active-treatment example only -
    // the app default page stays Home (Electron evidence).
    private readonly Dictionary<NavId, Microsoft.UI.Xaml.Shapes.Path> _navAccents;
    private readonly Dictionary<NavId, Microsoft.UI.Xaml.Shapes.Path> _topNavAccents;
    // Slice A nav presentation: icon tile + label per row, so
    // Navigate sets tile surface, label weight/colour and icon
    // stroke together (never one without the others).
    private readonly Dictionary<NavId, Border> _navTiles;
    private readonly Dictionary<NavId, Border> _topNavTiles;
    private readonly Dictionary<NavId, TextBlock> _navLabels;
    private readonly Dictionary<NavId, TextBlock> _topNavLabels;
    /// <summary>The one shell window, so pages (Home Lighting
    /// Studio shortcut) navigate through the shell and the nav /
    /// header state stays correct.</summary>
    public static MainWindow? Instance { get; private set; }

    private string? _bannerSignature;
    private bool _retryBusy;
    private Storyboard? _pageTransition;
    private bool _narrow;
    private NavId? _currentPage;
    private double _glowHeight;
    private Storyboard? _bannerTransition;
    private Microsoft.UI.Dispatching.DispatcherQueueTimer? _boundsSaveTimer;
    private bool _restoredInitialPage;
    private (double X, double Y, double W, double H, bool Maximised)? _lastNormalBounds;
    // One in-flight icon-colour animation per nav icon, so rapid
    // navigation cancels the previous tween instead of stacking.
    private readonly Dictionary<Microsoft.UI.Xaml.Shapes.Path, Storyboard>
        _iconTransitions = new();

    public MainWindow()
    {
        InitializeComponent();
        // Toggle white outer outline + sharp rendering at 1080p:
        // after every navigation, thicken each toggle track
        // border (stock template/animation untouched).
        // Peripheral (keyboard/mouse) switches are not touched.
        MainFrame.Navigated += (_, _) => ScheduleToggleOutlines();
        RootGrid.Loaded += (_, _) => ScheduleToggleOutlines();
        DiagnosticsLog.Write(LogSeverity.Info, "startup", "MainWindow InitializeComponent done.");
        // Sharpness proof (Dawood 2026-12-17): record the real
        // rasterization scale once the window is live, so a
        // blur report can be checked against evidence instead
        // of guessed at. 1.0 at 100% display scaling.
        RootGrid.Loaded += (_, _) =>
        {
            var scale = RootGrid.XamlRoot?.RasterizationScale ?? -1;
            DiagnosticsLog.Write(LogSeverity.Info, "sharpness",
                $"RasterizationScale={scale} window=" +
                $"{AppWindow.Size.Width}x{AppWindow.Size.Height}");
            _ = DiagnosticsLog.FlushAsync();
        };
        _ = DiagnosticsLog.FlushAsync();
        Instance = this;
        Title = "N/RGB — Neuro Engine";
        var savedWindowState = WindowStateStore.Load();
        RestoreWindowBounds(savedWindowState);
        // NOTE: OverlappedPresenter.PreferredMinimumWidth/Height do
        // not exist in Windows App SDK 1.6 (CS1061 on first real
        // Windows build); minimum window size is not enforced yet.
        var icon = Path.Combine(AppContext.BaseDirectory, "Assets", "icon.ico");
        if (File.Exists(icon)) AppWindow.SetIcon(icon);
        ExtendsContentIntoTitleBar = true; SetTitleBar(DragRegion); ApplyDarkTitleBar();
        RemoveSystemCaptionButtons();
        SidebarVersionText.Text =
            $"v{AppVersionText()} \u00b7 ASUS only";

        _navButtons = new Dictionary<NavId, Button[]>
        {
            [NavId.Home] = new[] { NavHome, TopNavHome },
            [NavId.LightingStudio] = new[] { NavStudio, TopNavStudio },
            [NavId.Compatibility] = new[] { NavCompat, TopNavCompat },
            [NavId.Settings] = new[] { NavSettings, TopNavSettings },
            [NavId.About] = new[] { NavAbout, TopNavAbout }
        };
        _navIcons = new Dictionary<NavId, Microsoft.UI.Xaml.Shapes.Path>
        {
            [NavId.Home] = NavIconHome,
            [NavId.LightingStudio] = NavIconStudio,
            [NavId.Compatibility] = NavIconCompat,
            [NavId.Settings] = NavIconSettings,
            [NavId.About] = NavIconAbout
        };

        _topNavIcons = new Dictionary<NavId, Microsoft.UI.Xaml.Shapes.Path>
        {
            [NavId.Home] = TopNavIconHome,
            [NavId.LightingStudio] = TopNavIconStudio,
            [NavId.Compatibility] = TopNavIconCompat,
            [NavId.Settings] = TopNavIconSettings,
            [NavId.About] = TopNavIconAbout
        };

        _navAccents = new Dictionary<NavId, Microsoft.UI.Xaml.Shapes.Path>
        {
            [NavId.Home] = NavIconHomeAccent,
            [NavId.LightingStudio] = NavIconStudioAccent,
            [NavId.Compatibility] = NavIconCompatAccent,
            [NavId.Settings] = NavIconSettingsAccent,
            [NavId.About] = NavIconAboutAccent
        };
        _topNavAccents = new Dictionary<NavId, Microsoft.UI.Xaml.Shapes.Path>
        {
            [NavId.Home] = TopNavIconHomeAccent,
            [NavId.LightingStudio] = TopNavIconStudioAccent,
            [NavId.Compatibility] = TopNavIconCompatAccent,
            [NavId.Settings] = TopNavIconSettingsAccent,
            [NavId.About] = TopNavIconAboutAccent
        };

        _navTiles = new Dictionary<NavId, Border>
        {
            [NavId.Home] = NavTileHome,
            [NavId.LightingStudio] = NavTileStudio,
            [NavId.Compatibility] = NavTileCompat,
            [NavId.Settings] = NavTileSettings,
            [NavId.About] = NavTileAbout
        };
        _topNavTiles = new Dictionary<NavId, Border>
        {
            [NavId.Home] = TopNavTileHome,
            [NavId.LightingStudio] = TopNavTileStudio,
            [NavId.Compatibility] = TopNavTileCompat,
            [NavId.Settings] = TopNavTileSettings,
            [NavId.About] = TopNavTileAbout
        };
        _navLabels = new Dictionary<NavId, TextBlock>
        {
            [NavId.Home] = NavLabelHome,
            [NavId.LightingStudio] = NavLabelStudio,
            [NavId.Compatibility] = NavLabelCompat,
            [NavId.Settings] = NavLabelSettings,
            [NavId.About] = NavLabelAbout
        };
        _topNavLabels = new Dictionary<NavId, TextBlock>
        {
            [NavId.Home] = TopNavLabelHome,
            [NavId.LightingStudio] = TopNavLabelStudio,
            [NavId.Compatibility] = TopNavLabelCompat,
            [NavId.Settings] = TopNavLabelSettings,
            [NavId.About] = TopNavLabelAbout
        };

        // Local brushes so the 150ms colour tween never leaks
        // into shared resources. Duotone reference: inactive
        // outer outline near-white #E6E9F5, inner detail purple
        // #8B5CF6 (PrimaryBrush).
        foreach (var navIcon in _navIcons.Values.Concat(_topNavIcons.Values))
            navIcon.Stroke = new SolidColorBrush(
                Color.FromArgb(255, 255, 255, 255));
        foreach (var accent in _navAccents.Values.Concat(_topNavAccents.Values))
            accent.Stroke = new SolidColorBrush(
                Color.FromArgb(255, 255, 255, 255));
        ApplyGlow(SyncCard, SidebarBorder);
        ApplyGlow(SidebarPreviewBox, SidebarBorder);
        SidebarStrip.SetState(App.State);
        ApplyCardShadow(GlobalBanner);
        TitleAccentBar.SizeChanged += (_, e) =>
        {
            // Rebuild the glow sprite only on a real height change,
            // not on every layout pass.
            if (Math.Abs(e.NewSize.Height - _glowHeight) < 0.5) return;
            _glowHeight = e.NewSize.Height;
            ApplyVioletGlow(TitleAccentBar);
        };
        DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
        var startPage = Enum.IsDefined(typeof(NavId), savedWindowState.PageId) &&
                        _pages.ContainsKey(savedWindowState.PageId)
            ? savedWindowState.PageId
            : NavId.Home;
        if (startPage == NavId.Home)
            Navigate(NavId.Home);
        else
            Navigate(startPage);
        _restoredInitialPage = true;
        DiagnosticsLog.Write(LogSeverity.Info, "startup", "Navigate Home done.");
        DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
        AppController.StateChanged += OnStateChanged;
        SizeChanged += OnSizeChanged;
        SidebarNavScroll.SizeChanged += (_, _) => DispatcherQueue.TryEnqueue(() => { UpdateSidebarDividerBalance(); UpdateSidebarNavFades(); });
        SidebarNavScroll.ViewChanged += (_, _) => UpdateSidebarNavFades();
        AppWindow.Changed += OnAppWindowBoundsChanged;
        Closed += async (_, _) =>
        {
            _boundsSaveTimer?.Stop();
            AppWindow.Changed -= OnAppWindowBoundsChanged;
            SaveCurrentBoundsNow();
            _pageTransition?.Stop();
            _bannerTransition?.Stop();
                foreach (var sb in _iconTransitions.Values) sb.Stop();
            _iconTransitions.Clear();
            AppController.StateChanged -= OnStateChanged;
            try
            {
                await App.Engine.DisposeAsync();
            }
            finally
            {
                SingleInstance.Release();
            }
        };
        OnStateChanged();
        DiagnosticsLog.Write(LogSeverity.Info, "startup", "OnStateChanged done.");
        DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
        TrayService.Initialize(this);
        DiagnosticsLog.Write(LogSeverity.Info, "startup", "TrayService Initialize done.");
        DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
        _ = BootThenRestoreAsync();
    }

    private static async Task BootThenRestoreAsync()
    {
        await AppController.BootAsync();
        await SettingsStore.RestoreLastLookAsync();
    }

    // Elevation glow for cards / active nav. ThemeShadow has no
    // colour, so this approximates the Electron shadow-card
    // (0 10px 30px -12px black 60%) and shadow-glow
    // (0 0 24px -4px violet 65%) with depth plus the primary border;
    // a coloured Composition shadow needs a shape visual that would
    // cover button content, so it is only used on the title bar.
    private static void ApplyGlow(UIElement element, UIElement receiver)
    {
        // Sharp pass (Dawood 2026-12-17): glow halo read as blur
        // at 100%, so no shadow; crisp 1px borders carry the edge.
        try { element.Shadow = null; element.Translation = Vector3.Zero; } catch { }
    }

    // Real violet glow (blur 20, opacity .65, primary) behind the
    // 4px title accent bar: a rounded-rect sprite visual in primary
    // with a Composition drop shadow, sized to the bar. The shape
    // matches the bar exactly, so covering it changes nothing.
    private static void ApplyVioletGlow(FrameworkElement element)
    {
        // Sharp pass: no blurred halo behind the title bar.
        try { ElementCompositionPreview.SetElementChildVisual(element, null); } catch { }
    }


    // Divider sits midway between About and the preview:
    // equal space above and below the line (Dawood 2026-12-16).
    // Small window: no free space, line stays 14 above preview
    // and the nav scrolls under it with the fade overlay.
    private void UpdateSidebarDividerBalance()
    {
        var free = SidebarNavScroll.ViewportHeight
            - SidebarNavScroll.ExtentHeight
            + SidebarDivider.Margin.Bottom - 14;
        var bottom = free > 0 ? 14 + free / 2 : 14;
        if (Math.Abs(SidebarDivider.Margin.Bottom - bottom) < 0.5) return;
        SidebarDivider.Margin = new Thickness(20, 14, 20, bottom);
    }


    // Top/bottom nav fades appear only while content is actually
    // scrolled past that edge, so items soften under the lines
    // instead of looking slice-cut (Dawood 2026-12-16).
    private void UpdateSidebarNavFades()
    {
        var top = Math.Clamp(SidebarNavScroll.VerticalOffset / 24.0, 0, 1);
        var remaining = SidebarNavScroll.ExtentHeight
            - SidebarNavScroll.ViewportHeight
            - SidebarNavScroll.VerticalOffset;
        var bottom = Math.Clamp(remaining / 24.0, 0, 1);
        SidebarNavFadeTop.Opacity = top;
        SidebarNavFade.Opacity = bottom;
    }

    private void OnSizeChanged(object sender, WindowSizeChangedEventArgs args)
    {
        // Electron breakpoints: sidebar below lg (1024) becomes the
        // top pill nav; main padding p-5 below md (768), p-8 above;
        // page title text-3xl below md, text-4xl above.
        var width = args.Size.Width;
        var narrow = false; // Dawood: sidebar design har size par waisa, icons change nahi
        var pad = width < 768 ? 20 : 32;
        TitleGrid.Padding = new Thickness(pad, pad, pad, 24);
        BannerGrid.Padding = new Thickness(pad, 0, pad, 0);
        PageTitleText.FontSize = width < 768 ? 30 : 36;
        PageTitleText.LineHeight = width < 768 ? 36 : 40;
        // Short window: preview shrinks so the nav middle gets
        // room; design otherwise unchanged.
        // Short window (Dawood 2026-12-16): preview/divider stay
        // fixed; the nav scrolls under the divider line with a
        // soft fade, preview never touches the line. Future nav
        // icons just extend the scroll area.
        if (narrow == _narrow) return;
        _narrow = narrow;
        SidebarBorder.Visibility = narrow ? Visibility.Collapsed : Visibility.Visible;
        SidebarColumn.Width = new GridLength(narrow ? 0 : 232); // 12 inset + 220 panel
        TopNavBorder.Visibility = narrow ? Visibility.Visible : Visibility.Collapsed;
        TopNavDivider.Visibility = narrow ? Visibility.Visible : Visibility.Collapsed;
        SidebarStrip.Visibility = narrow
            ? Visibility.Collapsed : Visibility.Visible;
    }

    private void OnStateChanged()
    {
        DispatcherQueue.TryEnqueue(() =>
        {
            var s = App.State;
            SyncGlobalBanner(s);
            // Y is the total controllable channels, not the selection.
            var total = (s.Detect?.ControllableChannels ?? new List<string>())
                .Distinct().ToList();
            var synced = Pages.PageHelpers.SyncedCount(total);
            PreviewEffectText.Text = AppState.EffectLabel(s.Effect);
            SidebarStrip.SetState(s);
            SyncStatusText.Text = $"{synced} of {total.Count} synced";
        });
    }

    // Global banner (Electron app-shell): one banner above every
    // page, driven by the existing App.State.Banner source. The
    // Electron shell keeps dismissible notices separate from the
    // persistent safe-mode / controller-not-detected banners; here
    // both share BannerMessage, so the two persistent titles are
    // the non-dismissible ones and everything else is a notice.
    private void SyncGlobalBanner(AppState s)
    {
        var banner = s.Banner;
        if (banner is null)
        {
            _bannerTransition?.Stop();
            _bannerTransition = null;
            GlobalBanner.Opacity = 1;
            GlobalBannerTransform.Y = 0;
            GlobalBanner.Visibility = Visibility.Collapsed;
            _bannerSignature = null;
            return;
        }
        var persistent = banner.Title is "Safe mode is on"
            or "Controller not detected";
        GlobalBannerTitle.Text = banner.Title;
        GlobalBannerDetail.Text = banner.Detail ?? "";
        GlobalBannerDetail.Visibility = string.IsNullOrEmpty(banner.Detail)
            ? Visibility.Collapsed : Visibility.Visible;
        GlobalBannerDismiss.Visibility = persistent
            ? Visibility.Collapsed : Visibility.Visible;
        GlobalBannerRetry.Visibility = banner.Retry
            ? Visibility.Visible : Visibility.Collapsed;
        GlobalBannerRetry.IsEnabled = !_retryBusy &&
            !s.PowerBusy && !s.Applying;
        GlobalBanner.Visibility = Visibility.Visible;

        // Fade-up once per new banner, not on every state notify.
        var signature = banner.Title + "|" + banner.Detail;
        if (signature == _bannerSignature) return;
        _bannerSignature = signature;
        try
        {
            if (!new UISettings().AnimationsEnabled) return;
        }
        catch { /* default to enabled */ }
        // Status motion 200ms ease-out, starting from the current
        // opacity/offset so a banner replacing another mid-fade
        // never flashes blank or jumps.
        var fromOpacity = GlobalBanner.Opacity;
        var fromY = GlobalBannerTransform.Y;
        _bannerTransition?.Stop();
        var spline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.01, 0), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) };
        var fade = new DoubleAnimationUsingKeyFrames();
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero),
            Value = Math.Min(fromOpacity, 0.85)
        });
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(200)),
            Value = 1, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
        });
        Storyboard.SetTarget(fade, GlobalBanner);
        Storyboard.SetTargetProperty(fade, "Opacity");
        var rise = new DoubleAnimationUsingKeyFrames();
        rise.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero),
            Value = Math.Clamp(fromY, 0, 6)
        });
        rise.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(200)),
            Value = 0, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
        });
        Storyboard.SetTarget(rise, GlobalBannerTransform);
        Storyboard.SetTargetProperty(rise, "Y");
        _bannerTransition = new Storyboard();
        _bannerTransition.Children.Add(fade);
        _bannerTransition.Children.Add(rise);
        _bannerTransition.Begin();
    }

    // Retry re-detects without destroying selection / confirmed
    // state (PageHelpers.RedetectPreservingAsync); a second click
    // while one is running is disabled, never queued silently.
    private async void GlobalBannerRetry_Click(object sender, RoutedEventArgs e)
    {
        if (_retryBusy) return;
        _retryBusy = true;
        GlobalBannerRetry.IsEnabled = false;
        try { await Pages.PageHelpers.RedetectPreservingAsync(); }
        finally
        {
            _retryBusy = false;
            GlobalBannerRetry.IsEnabled = true;
        }
    }

    /// <summary>Shell navigation for page shortcuts.</summary>
    public void NavigateTo(NavId page) => Navigate(page);

    private void GlobalBannerDismiss_Click(object sender, RoutedEventArgs e)
    {
        App.State.Banner = null;
        AppController.Notify();
    }

    private static void ResetScroll(Microsoft.UI.Xaml.DependencyObject root)
    {
        var count = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetChildrenCount(root);
        for (var i = 0; i < count; i++)
        {
            var child = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetChild(root, i);
            if (child is Microsoft.UI.Xaml.Controls.ScrollViewer sv &&
                sv.VerticalScrollMode == Microsoft.UI.Xaml.Controls.ScrollMode.Enabled)
                sv.ChangeView(null, 0, null, true);
            ResetScroll(child);
        }
    }

    private void Navigate(NavId page)
    {
        // Re-clicking the current page is a no-op (Electron setPage
        // to the same id does not remount or replay fade-up).
        if (_currentPage == page) return;
        _currentPage = page;
        App.State.CurrentPage = page;
        if (_restoredInitialPage)
            AppController.OnPageChanged(page);
        var info = _pages[page];
        MainFrame.Navigate(info.Page);
        // No back/forward UI in the shell: do not let navigation
        // stacks (and cached page references) grow without bound.
        MainFrame.BackStack.Clear();
        MainFrame.ForwardStack.Clear();
        DispatcherQueue.TryEnqueue(() =>
        {
            if (MainFrame.Content is Microsoft.UI.Xaml.Controls.Page p)
                ResetScroll(p);
        });
        PageTitleText.Text = info.Title;
        PageSubtitleText.Text = info.Subtitle;
        foreach (var (id, buttons) in _navButtons)
        {
            var active = id == page;
            if (_navIcons.TryGetValue(id, out var iconPath))
                AnimateIconColour(iconPath, active);
            if (_topNavIcons.TryGetValue(id, out var topIconPath))
                AnimateIconColour(topIconPath, active);
            if (_navAccents.TryGetValue(id, out var accentPath))
                AnimateAccentColour(accentPath, active);
            if (_topNavAccents.TryGetValue(id, out var topAccentPath))
                AnimateAccentColour(topAccentPath, active);
            // Tile + label state, same beat as the icon stroke:
            // active = translucent-white tile, white SemiBold
            // label; inactive = elevated tile + hairline,
            // muted Medium label.
            foreach (var tiles in new[] { _navTiles, _topNavTiles })
                if (tiles.TryGetValue(id, out var tile))
                {
                    tile.Background = (Brush)Application.Current.Resources[
                        active ? "NavTileActiveBgBrush"
                               : "NavTileInactiveBgBrush"];
                    tile.BorderBrush = (Brush)Application.Current.Resources[
                        active ? "NavTileActiveBorderBrush"
                               : "NavTileInactiveBorderBrush"];
                }
            foreach (var labels in new[] { _navLabels, _topNavLabels })
                if (labels.TryGetValue(id, out var label))
                {
                    label.FontWeight = active
                        ? Microsoft.UI.Text.FontWeights.SemiBold
                        : Microsoft.UI.Text.FontWeights.Medium;
                    label.Foreground = (Brush)Application.Current.Resources[
                        active ? "NavActiveBrush"
                               : "NavLabelInactiveBrush"];
                }
            foreach (var button in buttons)
            {
                var isPill = button.Style ==
                    (Style)Application.Current.Resources["PillNavButtonStyle"];
                button.Background = active
                    ? (Brush)Application.Current.Resources["VioletGradient"]
                    : isPill
                        ? (Brush)Application.Current.Resources["CardBrush"]
                        : new SolidColorBrush(Microsoft.UI.Colors.Transparent);
                button.Foreground = (Brush)Application.Current.Resources[
                    active ? "NavActiveBrush" : "NavLabelInactiveBrush"];
                button.FontWeight = active
                    ? Microsoft.UI.Text.FontWeights.SemiBold
                    : Microsoft.UI.Text.FontWeights.Medium;
                if (active && !isPill)
                    ApplyGlow(button, SidebarBorder);
                else
                {
                    button.Shadow = null;
                    button.Translation = Vector3.Zero;
                }
            }
        }
        PlayPageTransition();
        // Resting card shadow for every GlowCardStyle card on the
        // page just navigated to (after layout, so visuals exist).
        DispatcherQueue.TryEnqueue(ApplyCardShadows);
    }

    // Duotone accent: purple inner detail idle, lavender-white
    // on the active purple row (reference active treatment).
    private void AnimateAccentColour(
        Microsoft.UI.Xaml.Shapes.Path icon, bool active)
    {
        var target = active
            ? Color.FromArgb(255, 255, 255, 255)
            : Color.FromArgb(255, 255, 255, 255);
        if (icon.Stroke is not SolidColorBrush brush)
        {
            icon.Stroke = new SolidColorBrush(target);
            return;
        }
        if (_iconTransitions.TryGetValue(icon, out var previous))
        {
            previous.Stop();
            _iconTransitions.Remove(icon);
        }
        brush.Color = target;
    }

    // Icon colour 150ms ease-in-out on the icon's own brush;
    // reduced motion (or a non-local brush) settles instantly.
    private void AnimateIconColour(
        Microsoft.UI.Xaml.Shapes.Path icon, bool active)
    {
        var target = active
            ? Microsoft.UI.Colors.White
            : Color.FromArgb(255, 255, 255, 255);
        if (icon.Stroke is not SolidColorBrush brush)
        {
            icon.Stroke = new SolidColorBrush(target);
            return;
        }
        if (_iconTransitions.TryGetValue(icon, out var previous))
        {
            previous.Stop();
            _iconTransitions.Remove(icon);
        }
        var animations = true;
        try { animations = new UISettings().AnimationsEnabled; }
        catch { /* default to enabled */ }
        if (!animations || brush.Color == target)
        {
            brush.Color = target;
            return;
        }
        var anim = new ColorAnimation
        {
            To = target,
            Duration = new Duration(TimeSpan.FromMilliseconds(150)),
            EasingFunction = new CubicEase
                { EasingMode = EasingMode.EaseInOut }
        };
        Storyboard.SetTarget(anim, brush);
        Storyboard.SetTargetProperty(anim, "Color");
        var storyboard = new Storyboard();
        storyboard.Children.Add(anim);
        storyboard.Completed += (_, _) =>
        {
            brush.Color = target;
            _iconTransitions.Remove(icon);
        };
        _iconTransitions[icon] = storyboard;
        storyboard.Begin();
    }

    /// <summary>Resting card shadow, Electron shadow-card:
    /// 0 10px 30px black 60%, as a Composition drop shadow on each
    /// GlowCardStyle border's own visual (resting border is the
    /// Electron border token; the 4% primary ring inside
    /// shadow-card is not separately drawn). ThemeShadow cannot express the
    /// offset/blur/colour, and a child sprite would cover card
    /// content, so the element visual carries the shadow.</summary>
    private void ApplyCardShadows()
    {
        if (MainFrame.Content is DependencyObject root)
            ApplyCardShadows(root);
    }

    private void ApplyCardShadows(DependencyObject node)
    {
        if (node is Border border &&
            border.Style == (Style)Application.Current.Resources["GlowCardStyle"])
            ApplyCardShadow(border);
        var count = Microsoft.UI.Xaml.Media.VisualTreeHelper
            .GetChildrenCount(node);
        for (var i = 0; i < count; i++)
            ApplyCardShadows(Microsoft.UI.Xaml.Media.VisualTreeHelper
                .GetChild(node, i));
    }

    private static void ApplyCardShadow(Border card)
    {
        // Sharp pass: resting drop shadow (blur 30) softened every
        // card edge; removed, border contrast raised in Controls.
        try { var v = ElementCompositionPreview.GetElementVisual(card); if (v is Microsoft.UI.Composition.SpriteVisual sv) sv.Shadow = null; } catch { }
    }

    private void PlayPageTransition()
    {
        _pageTransition?.Stop();
        _pageTransition = null;
        MainFrame.Opacity = 1;
        FrameTransform.Y = 0;
    }

    private void Nav_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button b && b.Tag is string tag &&
            Enum.TryParse<NavId>(tag, out var page))
            Navigate(page);
    }

    internal static string AppVersionText()
    {
        var v = System.Reflection.Assembly.GetExecutingAssembly()
            .GetName().Version;
        return v is null ? "2.5" : $"{v.Major}.{v.Minor}";
    }

    [System.Runtime.InteropServices.DllImport("user32.dll")]
    private static extern int GetWindowLong(IntPtr hwnd, int index);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    private static extern int SetWindowLong(IntPtr hwnd, int index, int value);

    // Only Minimize and Close (Dawood, 2026-12-17): removing
    // WS_SYSMENU takes the whole system caption-button group
    // (including the dead maximise box) off the window; the
    // two buttons in the top-right corner are ours and work.
    // Fixed size stays: resize/maximise remain off.
    private void RemoveSystemCaptionButtons()
    {
        try
        {
            var hwnd = WinRT.Interop.WindowNative.GetWindowHandle(this);
            const int GWL_STYLE = -16;
            const int WS_SYSMENU = 0x00080000;
            const int WS_MAXIMIZEBOX = 0x00010000;
            var style = GetWindowLong(hwnd, GWL_STYLE);
            SetWindowLong(hwnd, GWL_STYLE,
                style & ~WS_SYSMENU & ~WS_MAXIMIZEBOX);
        }
        catch { /* caption cleanup is best-effort */ }
    }

    private void CaptionMinimize_Click(object sender, RoutedEventArgs e)
    {
        if (AppWindow.Presenter is OverlappedPresenter presenter)
            presenter.Minimize();
    }

    private void CaptionClose_Click(object sender, RoutedEventArgs e)
        => Close();

    [System.Runtime.InteropServices.DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);

    // Fixed window size (Dawood, 2026-12-17): the app always
    // opens at exactly this size, measured from the running
    // v2.1 window in his photo. Saved bounds never bring back
    // another size; resize and maximise are off so the layout
    // and sharpness never change. Minimize/close stay.
    public const int FixedWindowWidth = 1059;
    public const int FixedWindowHeight = 795;

    private void RestoreWindowBounds(WindowState saved)
    {
        try
        {
            var displayArea = DisplayArea.GetFromWindowId(
                AppWindow.Id, DisplayAreaFallback.Nearest);
            var work = displayArea.WorkArea;
            var width = Math.Min(FixedWindowWidth, work.Width);
            var height = Math.Min(FixedWindowHeight, work.Height);
            var x = work.X + Math.Max(0, (work.Width - width) / 2);
            var y = work.Y + Math.Max(0, (work.Height - height) / 2);
            AppWindow.MoveAndResize(
                new Windows.Graphics.RectInt32(x, y, width, height));
            _lastNormalBounds = (x, y, width, height, false);
            if (AppWindow.Presenter is OverlappedPresenter presenter)
            {
                presenter.IsResizable = false;
                presenter.IsMaximizable = false;
                presenter.IsMinimizable = true;
                // No system title bar at all (Dawood,
                // 2026-12-17): with the extended title bar the
                // framework still drew all three caption
                // buttons, including the dead maximise box.
                // Border stays; only our Minimize/Close show.
                presenter.SetBorderAndTitleBar(true, false);
            }
        }
        catch
        {
            AppWindow.Resize(new Windows.Graphics.SizeInt32(
                FixedWindowWidth, FixedWindowHeight));
        }
    }

    private void OnAppWindowBoundsChanged(
        AppWindow sender, AppWindowChangedEventArgs args)
    {
        if (!args.DidPositionChange && !args.DidSizeChange &&
            !args.DidPresenterChange)
            return;
        CaptureNormalBounds();
        if (_boundsSaveTimer is null)
        {
            _boundsSaveTimer = DispatcherQueue.CreateTimer();
            _boundsSaveTimer.Interval = TimeSpan.FromMilliseconds(500);
            _boundsSaveTimer.IsRepeating = false;
            _boundsSaveTimer.Tick += (_, _) => SaveCurrentBoundsNow();
        }
        _boundsSaveTimer.Stop();
        _boundsSaveTimer.Start();
    }

    private void CaptureNormalBounds()
    {
        try
        {
            if (!AppWindow.IsVisible) return;
            var presenter = AppWindow.Presenter as OverlappedPresenter;
            if (presenter?.State == OverlappedPresenterState.Minimized) return;
            var maximised = presenter?.State == OverlappedPresenterState.Maximized;
            if (maximised)
            {
                if (_lastNormalBounds is { } prev)
                    _lastNormalBounds = (prev.X, prev.Y, prev.W, prev.H, true);
                return;
            }
            var pos = AppWindow.Position;
            var size = AppWindow.Size;
            if (size.Width >= 640 && size.Height >= 480)
                _lastNormalBounds = (pos.X, pos.Y, size.Width, size.Height, false);
        }
        catch { /* best-effort bounds capture */ }
    }

    private void SaveCurrentBoundsNow()
    {
        CaptureNormalBounds();
        if (_lastNormalBounds is not { } b) return;
        WindowStateStore.SaveBounds(b.X, b.Y, b.W, b.H, b.Maximised);
    }

    private void ApplyDarkTitleBar()
    {
        try
        {
            var hwnd = WinRT.Interop.WindowNative.GetWindowHandle(this);
            int dark = 1;
            _ = DwmSetWindowAttribute(hwnd, 20, ref dark, sizeof(int));
            _ = DwmSetWindowAttribute(hwnd, 19, ref dark, sizeof(int));
            var tb = AppWindow.TitleBar;
            var bg = Color.FromArgb(0, 10, 15, 31);
            var fg = Color.FromArgb(255, 244, 245, 255);
            var hover = Color.FromArgb(255, 26, 34, 71);
            tb.BackgroundColor = bg;
            tb.InactiveBackgroundColor = bg;
            tb.ButtonBackgroundColor = bg;
            tb.ButtonInactiveBackgroundColor = bg;
            tb.ForegroundColor = fg;
            tb.ButtonForegroundColor = fg;
            tb.ButtonHoverBackgroundColor = hover;
            tb.ButtonHoverForegroundColor = fg;
            tb.InactiveForegroundColor = fg;
            tb.ButtonInactiveForegroundColor = fg;
        }
        catch { /* best-effort dark chrome */ }
    }

    private Microsoft.UI.Dispatching.DispatcherQueueTimer? _outlineTimer;
    private int _outlineRetries;

    private void ScheduleToggleOutlines()
    {
        // Template parts exist only after the page loads, so
        // retry a few times after navigation, then stop.
        _outlineRetries = 5;
        _outlineTimer ??= DispatcherQueue.CreateTimer();
        _outlineTimer.Interval = TimeSpan.FromMilliseconds(250);
        _outlineTimer.Tick -= OutlineTimer_Tick;
        _outlineTimer.Tick += OutlineTimer_Tick;
        _outlineTimer.Start();
        ApplyToggleOutlines();
    }

    private void OutlineTimer_Tick(
        Microsoft.UI.Dispatching.DispatcherQueueTimer sender, object args)
    {
        ApplyToggleOutlines();
        if (--_outlineRetries <= 0) sender.Stop();
    }

    private void ApplyToggleOutlines()
    {
        if (Content is not DependencyObject root) return;
        var queue = new Queue<DependencyObject>();
        queue.Enqueue(root);
        while (queue.Count > 0)
        {
            var node = queue.Dequeue();
            if (node is ToggleSwitch toggle &&
                !toggle.Name.Contains("Peripheral"))
                App.ApplyToggleOutline(toggle);
            for (var i = 0; i < VisualTreeHelper.GetChildrenCount(node); i++)
                queue.Enqueue(VisualTreeHelper.GetChild(node, i));
        }
    }
}

